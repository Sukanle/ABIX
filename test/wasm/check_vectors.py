#!/usr/bin/env python3
"""Validate the ABIX WASM profile conformance vectors.

This is a data checker, not a codec: it writes the canonical `.bin` vectors from
the hex recorded in `manifest.json` and `records_extra.json`, reads them back,
checks the contract ids, and verifies that the `.abix` fixture is a structurally
current artifact. The bytes are generated into `--out-dir` (the build tree in
ctest/CI) and are not tracked. It has no ABIX runtime dependency; AMC and ABIX
can run it directly while sharing the same JSON files.
"""

import argparse
import json
import pathlib
import struct
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
VECTORS = HERE / "vectors"
FIXTURES = HERE / "fixtures"
MAGIC = b"ABIX"
FORMAT_VERSION = 400000
HEADER_SIZE = 24
CONTRACT_DOMAIN = 0x6388D8A6274480D9
HASH_LO_OFFSET = 0xCBF29CE484222325
HASH_LO_PRIME = 0x100000001B3
HASH_HI_PRIME = 0xC2B2AE3D27D4EB4F
MASK64 = (1 << 64) - 1


def contract_id(profile: int, contract: int, features: int, pointer_bits: int, body: bytes) -> tuple[int, int]:
    lo = HASH_LO_OFFSET ^ CONTRACT_DOMAIN
    hi = (HASH_LO_PRIME + CONTRACT_DOMAIN) & MASK64

    def feed(data: bytes) -> None:
        nonlocal lo, hi
        for byte in data:
            lo = ((lo ^ byte) * HASH_LO_PRIME) & MASK64
            hi = ((hi ^ (byte + 31)) * HASH_HI_PRIME) & MASK64

    feed(struct.pack(">I", profile))
    feed(struct.pack(">I", contract))
    feed(struct.pack(">II", features, pointer_bits))
    feed(body)
    return lo, hi


def fail(message: str) -> None:
    print(f"error: {message}", file=sys.stderr)
    raise SystemExit(1)


def load_json(path: pathlib.Path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        fail(f"{path}: {error}")


def write_vector(name: str, file_name: str, expected: bytes, out_dir: pathlib.Path) -> None:
    if pathlib.PurePath(file_name).name != file_name:
        fail(f"{name}: vector file must be a bare name, got {file_name!r}")
    target = out_dir / file_name
    target.write_bytes(expected)
    actual = target.read_bytes()
    if actual != expected:
        fail(f"{name}: {target} does not match bytes_hex after writing")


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
    parser.add_argument(
        "--out-dir",
        type=pathlib.Path,
        help="directory for the generated .bin vectors (default: a temporary directory)",
    )
    args = parser.parse_args()

    if args.out_dir is None:
        temp = tempfile.TemporaryDirectory(prefix="abix-wasm-vectors-")
        out_dir = pathlib.Path(temp.name)
    else:
        out_dir = args.out_dir
    out_dir.mkdir(parents=True, exist_ok=True)

    manifest = load_json(VECTORS / "manifest.json")
    if manifest.get("profile") != "abix-wasm/1":
        fail("manifest profile must be abix-wasm/1")
    if manifest.get("wasm_profile_version") != 100000:
        fail("manifest wasm_profile_version must be 0.1.0 packed")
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
        write_vector(name, case["file"], expected, out_dir)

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

    contract_vectors = load_json(VECTORS / "contract_id.json")
    if contract_vectors.get("domain") != hex(CONTRACT_DOMAIN):
        fail("contract_id domain does not match ABIX_WASM_CONTRACT_DOMAIN")
    if contract_vectors.get("endianness") != "big":
        fail("contract_id endianness must be big")
    contract_cases = contract_vectors.get("cases", [])
    for case in contract_cases:
        body = bytes.fromhex(case["body_hex"])
        lo, hi = contract_id(
            contract_vectors["wasm_profile_version"],
            contract_vectors["wasm_contract_version"],
            contract_vectors["features_mask"],
            contract_vectors["guest_pointer_bits"],
            body,
        )
        if case["id_lo"] != f"0x{lo:016x}" or case["id_hi"] != f"0x{hi:016x}":
            fail(f"contract id mismatch for {case['name']}")

    feature_contracts = load_json(VECTORS / "contract_id_features.json")
    if feature_contracts.get("schema") != "abix.wasmcontract/1":
        fail("contract_id_features schema must be abix.wasmcontract/1")
    if feature_contracts.get("wasm_profile_version") != 100000:
        fail("contract_id_features profile must stay 0.1.0 packed")
    if feature_contracts.get("wasm_contract_version") != 100000:
        fail("contract_id_features contract must stay 0.1.0 packed")
    if feature_contracts.get("domain") != hex(CONTRACT_DOMAIN):
        fail("contract_id_features domain does not match ABIX_WASM_CONTRACT_DOMAIN")
    feature_cases = feature_contracts.get("cases", [])
    for case in feature_cases:
        body = bytes.fromhex(case["body_hex"])
        lo, hi = contract_id(
            feature_contracts["wasm_profile_version"],
            feature_contracts["wasm_contract_version"],
            case["features_mask"],
            case["guest_pointer_bits"],
            body,
        )
        if case["id_lo"] != f"0x{lo:016x}" or case["id_hi"] != f"0x{hi:016x}":
            fail(f"feature contract id mismatch for {case['name']}")
    if {case["guest_pointer_bits"] for case in feature_cases} != {32, 64}:
        fail("contract_id_features must cover both wasm32 and wasm64")

    records = load_json(VECTORS / "records_extra.json")
    if records.get("profile") != "abix-wasm/1":
        fail("records_extra profile must be abix-wasm/1")
    record_cases = records.get("cases", [])
    for case in record_cases:
        expected = bytes.fromhex(case["bytes_hex"])
        write_vector(case["name"], case["file"], expected, out_dir)

    classification = load_json(VECTORS / "classification.json")
    if classification.get("fixture_classification") != "safe":
        fail("the fixture must classify as safe")
    unsafe = classification.get("unsafe", [])
    missing = sorted(set(unsafe) - ids)
    if missing:
        fail(f"classification references unknown rejection ids: {missing}")
    for key, code in classification.get("load_gate", {}).items():
        if code not in ids:
            fail(f"load gate {key} references unknown diagnostic id {code}")

    print(
        f"ok: {len(seen)} canonical vectors, {len(ids)} rejection ids, "
        f"{len(contract_cases)} body + {len(feature_cases)} feature-matrix contract ids, {len(record_cases)} additive records, "
        f"{len(unsafe)} classified unsafe cases, "
        f"{fixture.name} format_version={FORMAT_VERSION}, vectors in {out_dir}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
