#!/usr/bin/env python3
"""Freeze the exported C ABI of the runtime shared libraries.

The C surface is small on purpose: every dynamic symbol in
`libabix-runtime-rcu`, `libabix-runtime-pool`, `libabix-runtime-search`,
`libabix-binary` and `libabix-interface-abi` must be on this list. A new export is an ABI decision, so it
has to update the list (and the relevant version macro) explicitly.

Linux only: `nm -D --defined-only --format=posix` is the portable spelling for
the ELF case. macOS uses a different nm invocation and is left to the platform
CI when it comes back.
"""

import argparse
import subprocess
import sys

ALLOWED = {
    "rcu": {
        "abix_allocator_alloc",
        "abix_allocator_alloc_temporary",
        "abix_allocator_free",
        "abix_allocator_free_temporary",
        "abix_allocator_get",
        "abix_allocator_set",
        "abix_runtime_abi_version",
        "abix_runtime_domain",
        "abix_runtime_domain_api",
        "abix_runtime_domain_handle",
        "abix_runtime_next_module_id",
        "abix_runtime_process",
        "abix_runtime_rcu_layout",
        "abix_runtime_rcu_thread",
    },
    "pool": {
        "abix_runtime_slot_pool",
    },
    "search": {
        "abix_hash_index_build",
        "abix_hash_index_destroy",
        "abix_lookup_find_entry",
        "abix_lookup_find_index",
        "abix_search_abi_version",
    },
    "binary": {
        "abix_binary_abi_version",
        "abix_binary_free",
        "abix_binary_info",
        "abix_binary_is_elf",
        "abix_binary_is_macho",
        "abix_binary_is_pe",
        "abix_binary_parse",
        "abix_binary_read_region",
    },
    "interface": {
        "abix_interface_catalog_create",
        "abix_interface_catalog_destroy",
        "abix_interface_catalog_interface_capacity",
        "abix_interface_catalog_interface_count",
        "abix_interface_catalog_module_capacity",
        "abix_interface_catalog_module_count",
        "abix_interface_find",
        "abix_interface_find_all",
        "abix_interface_lifecycle_version",
        "abix_interface_register",
        "abix_interface_unregister",
        "abix_lease_acquire",
        "abix_lease_count",
        "abix_lease_release",
        "abix_module_control_create",
        "abix_module_control_destroy",
        "abix_module_control_instance",
        "abix_module_control_set_name",
        "abix_module_discover",
        "abix_wait_idle",
    },
}


def exported_symbols(nm, library):
    result = subprocess.run(
        [nm, "-D", "--defined-only", "--format=posix", library],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        print(f"nm failed for {library}: {result.stderr.strip()}", file=sys.stderr)
        return None
    names = set()
    for line in result.stdout.splitlines():
        fields = line.split()
        if fields:
            # A versioned symbol is `name@@version`; the ABI name is the base.
            names.add(fields[0].split("@", 1)[0])
    return names


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--nm", required=True, help="nm executable")
    parser.add_argument("--rcu", required=True, help="libabix-runtime-rcu shared library")
    parser.add_argument("--pool", required=True, help="libabix-runtime-pool shared library")
    parser.add_argument("--search", required=True, help="libabix-runtime-search shared library")
    parser.add_argument("--binary", required=True, help="libabix-binary shared library")
    parser.add_argument("--interface", required=True, help="libabix-interface-abi shared library")
    args = parser.parse_args()

    failed = False
    for role, library in (
        ("rcu", args.rcu),
        ("pool", args.pool),
        ("search", args.search),
        ("binary", args.binary),
        ("interface", args.interface),
    ):
        actual = exported_symbols(args.nm, library)
        if actual is None:
            failed = True
            continue
        expected = ALLOWED[role]
        missing = expected - actual
        extra = actual - expected
        if not missing and not extra:
            print(f"PASS {role}: {len(actual)} exported C symbols")
            continue
        failed = True
        print(f"FAIL {role}: exported C ABI changed", file=sys.stderr)
        for name in sorted(missing):
            print(f"  missing: {name}", file=sys.stderr)
        for name in sorted(extra):
            print(f"  unexpected: {name}", file=sys.stderr)
        print(f"  library: {library}", file=sys.stderr)

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
