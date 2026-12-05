#!/usr/bin/env python3
"""Guard the Interface polymorphic forwarding layer.

`InterfaceRef`, `Proxy` and `Declaration` resolve an adapter once and then call
the native function pointer directly. That is the point of the Interface layer:
type-safe, non-intrusive, and no extra dispatch on the call. Exporting them
through the C ABI would add a per-call indirect hop and lose the template type
safety, so this check fails if any of those headers grows an export macro or a
C-linkage entry point.

The contract records themselves live in `SKL/ABIX/CABI/Interface.h`; only that
header is part of the C ABI.
"""

import argparse
import pathlib
import re
import sys

HEADERS = (
    "Interface/Ref.h",
    "Interface/Proxy.h",
    "Interface/Declaration.h",
)

FORBIDDEN = {
    "SKL_ABIX_DLL_EXPORT": "an exported symbol",
    "ABIX_DEFINE_MODULE_QUERY": "a C provider entry",
    'extern "C"': "a C-linkage block",
}


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--include-dir", required=True)
    args = parser.parse_args()

    include_dir = pathlib.Path(args.include_dir) / "SKL" / "ABIX"
    failures = []
    for header in HEADERS:
        path = include_dir / header
        if not path.is_file():
            failures.append("%s: missing" % header)
            continue
        text = strip_comments(path.read_text(encoding="utf-8"))
        for token, why in FORBIDDEN.items():
            if token in text:
                failures.append("%s: found %r (%s)" % (header, token, why))

    if failures:
        for failure in failures:
            print("FAIL %s" % failure, file=sys.stderr)
        return 1
    print("Interface forwarding layer is inline-only (%d headers)" % len(HEADERS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
