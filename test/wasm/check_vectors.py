#!/usr/bin/env python3
"""Validate the ABIX WASM profile conformance vectors.

This is a data checker, not a codec: it verifies that the committed `.bin`
files match the hex recorded in `manifest.json`, that the profile version is
pinned, and that the `.abix` fixture is a structurally current artifact. It has
no ABIX runtime dependency and is deliberately not wired into CMake or ctest;
AMC and ABIX can run it directly while sharing the same files.
"""

import argparse
import json
import pathlib
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
VECTORS = HERE / "vectors"
FIXTURES = HERE / "fixtures"
MAGIC = b"ABIX"
FORMAT_VERSION = 400000
HEADER_SIZE = 24


def fail(message: str) -> None:
    print(f"error: {message}", file=sys.stderr)
    raise SystemExit(1)


def load_json(path: pathlib.Path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        fail(f"{path}: {error}")


def check_abi_fixture(path: pathlib.Path) -> None:
    data = path.read_bytes()
    if len(data) < HEADER_SIZE:
        fail(f"{path}: shorter than the {HEADER_SIZE}-byte header")
    if data[:4] != MAGIC:
        fail(f"{path}: magic is {data[:4]!r}, expected {MAGIC!r}")
    (version,) = struct.unpack_from("<I", data, 4)
    if version != FORMAT_VERSION:
        fail(f"{path}: format_version is {version}, expected {FORMAT_VERSION}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true", help="write each .bin from its manifest hex")
    args = parser.parse_args()

    manifest = load_json(VECTORS / "manifest.json")
    if manifest.get("profile") != "abix-wasm/1":
        fail("manifest profile must be abix-wasm/1")
    if manifest.get("wasm_profile_version") != 1:
        fail("manifest wasm_profile_version must be 1")
    if manifest.get("endianness") != "little":
        fail("manifest endianness must be little")
    if manifest.get("record_layout") != "packed":
        fail("manifest record_layout must be packed")

    fixture = (VECTORS / manifest["abi_fixture"]).resolve()
    check_abi_fixture(fixture)

    seen = set()
    for case in manifest.get("cases", []):
        name = case["name"]
        if name in seen:
            fail(f"duplicate vector name {name}")
        seen.add(name)
        try:
            expected = bytes.fromhex(case["bytes_hex"])
        except ValueError as error:
            fail(f"{name}: invalid bytes_hex: {error}")
        target = VECTORS / case["file"]
        if args.write:
            target.write_bytes(expected)
        if not target.is_file():
            fail(f"{name}: missing {target}")
        actual = target.read_bytes()
        if actual != expected:
            fail(f"{name}: {target.name} has {len(actual)} bytes, expected {len(expected)} from bytes_hex")

    rejections = load_json(VECTORS / "rejections.json")
    if rejections.get("profile") != manifest["profile"]:
        fail("rejections profile does not match the manifest")
    ids = set()
    for item in rejections.get("rejections", []):
        code = item["id"]
        if not code.startswith("wasm."):
            fail(f"diagnostic id {code!r} must start with wasm.")
        if code in ids:
            fail(f"duplicate diagnostic id {code}")
        ids.add(code)

    print(
        f"ok: {len(seen)} canonical vectors, {len(ids)} rejection ids, {fixture.name} format_version={FORMAT_VERSION}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
