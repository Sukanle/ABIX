#!/usr/bin/env python3
"""Keep the installed ABIX layout metadata in lockstep with the C headers.

`cmake/lease_api.json` and `cmake/owner_handle.json` are consumed by AMC to
generate its Host lease/owner constants. They must carry the same packed ABI
version and the same 64-bit layout as `CABI/OwnerLease.h`; a stale value makes
AMC disagree with the header and fail closed at run time.

This check does not parse the header itself. It generates a C11 translation
unit whose `static_assert`s compare the header macros/sizes/offsets against the
JSON values, then compiles it. The compiler is the authority.
"""

import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import pathlib


def load(path):
    return json.loads(pathlib.Path(path).read_text(encoding="utf-8"))


def build_source(lease, owner, native_bits, skipped):
    lines = [
        "#include <stddef.h>",
        '#include "SKL/ABIX/CABI/Config.h"',
        '#include "SKL/ABIX/CABI/OwnerLease.h"',
        "",
    ]

    # Version values are pointer-width independent: always check them.
    lines.append('static_assert(ABIX_LEASE_API_VERSION == %du, "lease_api.json abi_version");' % lease["abi_version"])
    if "abi_version" in owner:
        lines.append(
            'static_assert(ABIX_OWNER_ABI_VERSION == %du, "owner_handle.json abi_version");' % owner["abi_version"]
        )
    if "owner_lease_abi_version" in owner:
        lines.append(
            'static_assert(ABIX_OWNER_LEASE_ABI_VERSION == %du, "owner_handle.json owner_lease_abi_version");'
            % owner["owner_lease_abi_version"]
        )
    for name, value in lease["status"].items():
        lines.append('static_assert(%s == %du, "lease_api.json status %s");' % (name, value, name))

    # Sizes/offsets/alignment are canonical 64-bit facts. On another pointer
    # width the header derives them from the target, so skip those assertions
    # instead of failing the check on a 32-bit host.
    if lease["pointer_width"] == native_bits:
        lines.append(
            'static_assert(sizeof(abix_lease_api) == %du, "lease_api.json struct_size");' % lease["struct_size"]
        )
        lines.append('static_assert(_Alignof(abix_lease_api) == %du, "lease_api.json align");' % lease["align"])
        for field in lease["fields"]:
            lines.append(
                'static_assert(offsetof(abix_lease_api, %s) == %du, "lease_api.json field %s");'
                % (field["name"], field["offset"], field["name"])
            )
    else:
        skipped.append(
            "lease_api.json layout (%d-bit canonical, host is %d-bit)" % (lease["pointer_width"], native_bits)
        )

    if owner["pointer_width"] == native_bits:
        lines.append('static_assert(sizeof(abix_owner_handle) == %du, "owner_handle.json size");' % owner["size"])
        lines.append('static_assert(_Alignof(abix_owner_handle) == %du, "owner_handle.json align");' % owner["align"])
        for field in owner["fields"]:
            lines.append(
                'static_assert(offsetof(abix_owner_handle, %s) == %du, "owner_handle.json field %s");'
                % (field["name"], field["offset"], field["name"])
            )
    else:
        skipped.append(
            "owner_handle.json layout (%d-bit canonical, host is %d-bit)" % (owner["pointer_width"], native_bits)
        )

    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--include-dir", required=True)
    parser.add_argument("--cmake-dir", required=True)
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    args = parser.parse_args()

    cmake_dir = pathlib.Path(args.cmake_dir)
    lease = load(cmake_dir / "lease_api.json")
    owner = load(cmake_dir / "owner_handle.json")
    native_bits = struct.calcsize("P") * 8
    skipped = []
    source = build_source(lease, owner, native_bits, skipped)

    work = tempfile.mkdtemp(prefix="abix-metadata.")
    try:
        tu = pathlib.Path(work) / "tu.c"
        tu.write_text(source, encoding="utf-8")
        command = [
            args.cc,
            "-std=c11",
            "-pedantic-errors",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-fsyntax-only",
            "-I",
            os.path.abspath(args.include_dir),
            str(tu),
        ]
        result = subprocess.run(command, capture_output=True, text=True)
        if result.returncode != 0:
            print("FAIL cmake metadata does not match CABI/OwnerLease.h", file=sys.stderr)
            print(result.stdout, file=sys.stderr)
            print(result.stderr, file=sys.stderr)
            return 1
    finally:
        shutil.rmtree(work, ignore_errors=True)

    if skipped:
        for item in skipped:
            print("skip %s" % item)
    print("cmake metadata matches CABI/OwnerLease.h")
    return 0


if __name__ == "__main__":
    sys.exit(main())
