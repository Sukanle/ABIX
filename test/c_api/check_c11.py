#!/usr/bin/env python3
"""Gate every CABI header on C11.

`include/SKL/ABIX/CABI/` is the C11-only C ABI root. This script compiles each
header as its own translation unit with `-std=c11 -pedantic-errors`, and then
compiles the umbrellas (`CAPI.h`, `Binary.h`, `Search.h`, `WASM.h`) both alone
and together. The compatibility umbrella `SKL/ABIX/CAPI.h` is checked too.

The compile is the authority: a header that only works because a C++ compiler
was used fails here. `#ifdef __cplusplus` blocks are allowed (every CABI header
needs the `extern "C"` bracket), so a raw token grep would report false
positives and is not used.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile


UMBRELLAS = [
    "SKL/ABIX/CABI/CAPI.h",
    "SKL/ABIX/CABI/Binary.h",
    "SKL/ABIX/CABI/Search.h",
    "SKL/ABIX/CABI/WASM.h",
    "SKL/ABIX/CAPI.h",
]


def discover(include_dir):
    root = os.path.join(include_dir, "SKL", "ABIX", "CABI")
    headers = []
    for directory, _dirs, files in os.walk(root):
        for name in files:
            if not name.endswith(".h"):
                continue
            full = os.path.join(directory, name)
            headers.append(os.path.relpath(full, include_dir).replace(os.sep, "/"))
    return sorted(headers)


def compile_one(cc, include_dir, work, name, sources):
    source = os.path.join(work, "tu.c")
    with open(source, "w", encoding="utf-8") as handle:
        for header in sources:
            handle.write('#include "%s"\n' % header)
        handle.write("int main(void) { return 0; }\n")
    command = [
        cc,
        "-std=c11",
        "-pedantic-errors",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-fsyntax-only",
        "-I",
        include_dir,
        source,
    ]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        print("FAIL %s" % name, file=sys.stderr)
        print(result.stdout, file=sys.stderr)
        print(result.stderr, file=sys.stderr)
        return False
    print("ok   %s" % name)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--include-dir", required=True)
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--no-umbrellas", action="store_true")
    args = parser.parse_args()

    include_dir = os.path.abspath(args.include_dir)
    headers = discover(include_dir)
    if not headers:
        print("no CABI headers under %s" % include_dir, file=sys.stderr)
        return 1

    ok = True
    work = tempfile.mkdtemp(prefix="abix-cabi-c11.")
    try:
        for header in headers:
            if not compile_one(args.cc, include_dir, work, header, [header]):
                ok = False

        if not args.no_umbrellas:
            for header in UMBRELLAS:
                if not os.path.exists(os.path.join(include_dir, header)):
                    print("FAIL missing umbrella %s" % header, file=sys.stderr)
                    ok = False
                    continue
                if not compile_one(args.cc, include_dir, work, header, [header]):
                    ok = False
            if not compile_one(args.cc, include_dir, work, "all umbrellas", UMBRELLAS):
                ok = False
    finally:
        shutil.rmtree(work, ignore_errors=True)

    if not ok:
        print("CABI C11 gate failed with %s" % args.cc, file=sys.stderr)
        return 1
    print("CABI C11 gate passed with %s (%d headers)" % (args.cc, len(headers)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
