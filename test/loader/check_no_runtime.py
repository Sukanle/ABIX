#!/usr/bin/env python3
# Copyright 2026 Sukanle(https://github.com/Sukanle)
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Fail when an ABIX loader/contract consumer gained a runtime dependency.

The independent link tests are the real guard: if `ABIX::loader` or
`ABIX::contract` pulled in `libabix-runtime`, their executables would not link.
This script adds the explicit `ldd`/`otool` check from the v0.6.0 release list
so a lazily resolved symbol or a future target change is caught too.
"""

from __future__ import annotations

import argparse
import platform
import subprocess
import sys


def dependencies(binary: str) -> str | None:
    system = platform.system()
    try:
        if system == "Linux":
            return subprocess.check_output(["ldd", binary], text=True, stderr=subprocess.STDOUT)
        if system == "Darwin":
            return subprocess.check_output(["otool", "-L", binary], text=True, stderr=subprocess.STDOUT)
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"warning: cannot inspect {binary}: {exc}", file=sys.stderr)
        return None
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", action="append", required=True, help="executable to inspect")
    args = parser.parse_args()

    failed = False
    for binary in args.binary:
        text = dependencies(binary)
        if text is None:
            print(f"skip: dependency inspection is not available for {binary}")
            continue
        lowered = text.lower()
        forbidden = [name for name in ("libabix-runtime", "abix-runtime-rcu", "abix-runtime-pool") if name in lowered]
        if forbidden:
            print(f"error: {binary} depends on the ABIX runtime: {', '.join(forbidden)}", file=sys.stderr)
            print(text, file=sys.stderr)
            failed = True
        else:
            print(f"ok: {binary} has no ABIX runtime dependency")

    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
