#!/usr/bin/env python3
"""Check ABI surfaces and shared-library closure for the mcpp build.

The rules enforced here are the ones the interface-mode plan depends on:

* a C ABI library defines only ``abix_*`` symbols;
* a C++ module library defines no ``abix_*`` symbols;
* the process-wide allocator has exactly one definition, in ``libstate``;
* every shared library can be loaded by a process that links nothing else
  (``dlopen(..., RTLD_NOW)``), so a C consumer does not inherit the test
  executable's static closure.

Usage:
    python3 scripts/check_abi_surfaces.py [--bin <dir>]
"""

from __future__ import annotations

import argparse
import ctypes
import os
import re
import subprocess
import sys
from pathlib import Path

CPP_SYMBOL = re.compile(r"^_Z(N|GI|TV|TI|GV)3skl")

# Libraries that must expose only the C ABI.
CAPI_LIBS = {
    "libstate.so": ("abix_allocator_", "abix_runtime_"),
    "libinterface-capi.so": ("abix_interface_", "abix_lease_", "abix_module_", "abix_wait_idle"),
    "libbinary-capi.so": ("abix_binary_",),
    "libloader-capi.so": ("abix_module_", "abix_loader_"),
    "libruntime-capi.so": ("abix_hash_index_", "abix_lookup_", "abix_runtime_slot_pool", "abix_search_abi_version"),
}

# Domain libraries that still need their C ABI wrapper split out. They are
# reported so the remaining work stays visible, not silently accepted.
PENDING_MIXED: set[str] = set()

# Libraries that must expose only C++ module symbols.
CXX_LIBS = {
    "libinterface.so",
    "libutils.so",
    "libutils-core.so",
    "libloader.so",
    "libbinary.so",
    "libruntime.so",
}

# Definitions that must exist in exactly one library.
ALLOCATOR_SYMBOLS = {
    "abix_allocator_set",
    "abix_allocator_get",
    "abix_allocator_alloc",
    "abix_allocator_free",
    "abix_allocator_alloc_temporary",
    "abix_allocator_free_temporary",
}
STATE_LIB = "libstate.so"

# The loader-only C consumer must not pull the runtime state or hash index in
# through its link closure, even indirectly.
LOADER_ONLY_CONSUMER = Path("loader-capi") / "c" / "loader_abi"
LOADER_ONLY_FORBIDDEN = ("libstate.so", "libruntime-capi.so")

# Exact C ABI publication lists read by mcpp `exports`.
EXPORT_FILES = {
    "libstate.so": Path("packages/state/abi/exports.txt"),
    "libruntime-capi.so": Path("packages/runtime-capi/abi/exports.txt"),
    "libinterface-capi.so": Path("packages/interface-capi/abi/exports.txt"),
    "libbinary-capi.so": Path("packages/binary-capi/abi/exports.txt"),
    "libloader-capi.so": Path("packages/loader-capi/abi/exports.txt"),
}


def read_export_list(path: Path) -> set[str]:
    return {
        line.strip() for line in path.read_text().splitlines() if line.strip() and not line.lstrip().startswith("#")
    }


def logical_name(name: str) -> str:
    """Map a consumer copy (libskl_abix_interface.so) back to its artifact name."""
    if name.startswith("libabix_test_plugin_"):
        return name
    if name.startswith("libskl_abix_"):
        return "lib" + name[len("libskl_abix_") :]
    if name.startswith("libabix_"):
        return "lib" + name[len("libabix_") :]
    return name


def dynamic_symbols(path: Path) -> tuple[set[str], set[str]]:
    """Return (defined, undefined) dynamic symbol names."""
    output = subprocess.run(
        ["nm", "-D", "--defined-only", str(path)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    defined = {line.split()[-1] for line in output.splitlines() if len(line.split()) >= 3}

    output = subprocess.run(
        ["nm", "-D", str(path)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    undefined = {line.split()[-1] for line in output.splitlines() if line.split() and line.split()[0] == "U"}
    return defined, undefined


def load_only(path: Path) -> str | None:
    """dlopen with RTLD_NOW in this process; return an error string or None."""
    try:
        ctypes.CDLL(str(path), mode=os.RTLD_NOW)
        return None
    except OSError as exc:
        return str(exc)


def find_loader_consumer(bin_dir: Path) -> Path | None:
    """Locate the loader-only C consumer.

    `mcpp build` and `mcpp test` may use different fingerprint directories, so
    the newest bin directory is not guaranteed to contain the test program.
    Fall back to a sibling fingerprint when the selected one has no tests.
    """
    direct = bin_dir / LOADER_ONLY_CONSUMER
    if direct.exists():
        return direct
    candidates = sorted(
        (path for path in bin_dir.parent.parent.glob(f"*/bin/{LOADER_ONLY_CONSUMER}") if path.is_file()),
        key=lambda path: path.stat().st_mtime,
        reverse=True,
    )
    return candidates[0] if candidates else None


def link_closure_has(path: Path, forbidden: tuple[str, ...]) -> list[str]:
    """Return the forbidden library names present in ldd's recursive closure."""
    output = subprocess.run(
        ["ldd", str(path)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    return [name for name in forbidden if name in output]


def newest_bin_dir() -> Path:
    candidates = sorted(
        (p for p in Path("target").glob("*/[0-9a-f]*/bin") if p.is_dir()),
        key=lambda p: p.stat().st_mtime,
        reverse=True,
    )
    if not candidates:
        raise SystemExit("no target/<triple>/<fingerprint>/bin directory found")
    return candidates[0]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bin", type=Path, default=None)
    args = parser.parse_args()
    bin_dir = args.bin or newest_bin_dir()
    print(f"checking {bin_dir}")

    failures: list[str] = []
    libraries = sorted(bin_dir.glob("lib*.so"))
    if not libraries:
        raise SystemExit(f"no shared libraries in {bin_dir}")

    allocator_definitions: dict[str, list[str]] = {}

    for lib in libraries:
        if "test_plugin" in lib.name:
            continue
        name = logical_name(lib.name)
        defined, undefined = dynamic_symbols(lib)
        cpp = {s for s in defined if CPP_SYMBOL.match(s)}
        abix = {s for s in defined if s.startswith("abix_")}

        for symbol in sorted(defined & ALLOCATOR_SYMBOLS):
            allocator_definitions.setdefault(symbol, []).append(name)

        if name in EXPORT_FILES:
            expected = read_export_list(EXPORT_FILES[name])
            actual = {symbol for symbol in defined if symbol.startswith("abix_")}
            missing = expected - actual
            extra = actual - expected
            if missing:
                failures.append(f"{lib.name}: exact exports missing definitions: {sorted(missing)}")
            if extra:
                failures.append(f"{lib.name}: exact exports contains undefined symbols: {sorted(extra)}")

        rules = CAPI_LIBS.get(name)
        if rules is not None:
            if cpp:
                failures.append(f"{lib.name}: C ABI library exports {len(cpp)} C++ module symbols")
            if not any(symbol.startswith(prefix) for prefix in rules for symbol in abix):
                failures.append(f"{lib.name}: C ABI library defines no expected symbol ({', '.join(rules)})")
        elif name in CXX_LIBS:
            if abix:
                failures.append(f"{lib.name}: C++ library exports {len(abix)} abix_* symbols")

        error = load_only(lib)
        if error is not None:
            failures.append(f"{lib.name}: RTLD_NOW failed: {error}")

        if name == STATE_LIB:
            continue
        if name in PENDING_MIXED:
            print(f"note: {lib.name}: pending C ABI split (abix={len(abix)}, cpp={len(cpp)})")
        elif abix and name not in CAPI_LIBS and name not in CXX_LIBS:
            # Still-mixed domain libraries are reported, not failed, until the
            # remaining C ABI wrappers are split out.
            print(f"note: {lib.name}: still mixed (abix={len(abix)}, cpp={len(cpp)})")

    for symbol, owners in allocator_definitions.items():
        if sorted(set(owners)) != [STATE_LIB]:
            failures.append(f"{symbol}: defined in {sorted(set(owners))}, expected only {STATE_LIB}")

    for symbol in sorted(ALLOCATOR_SYMBOLS - set(allocator_definitions)):
        failures.append(f"{symbol}: not defined by {STATE_LIB}")

    consumer = find_loader_consumer(bin_dir)
    if consumer is None:
        failures.append(f"{LOADER_ONLY_CONSUMER}: loader-only C consumer was not built")
    else:
        leaked = link_closure_has(consumer, LOADER_ONLY_FORBIDDEN)
        if leaked:
            failures.append(f"{LOADER_ONLY_CONSUMER}: loader-only consumer links {leaked}")

    if failures:
        print("\nFAIL")
        for failure in failures:
            print(f"  - {failure}")
        return 1

    print("OK: ABI surfaces and shared-library closure")
    return 0


if __name__ == "__main__":
    sys.exit(main())
