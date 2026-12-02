#!/usr/bin/env python3
"""Exhaustive TSO search for the RCU reader publish/exit protocol.

This is a small state-space model of `Domain::enter()` / `Domain::exit()` and the
writer's `readers_passed()` scan, not a benchmark. It exists because the two
memory orders are easy to get subtly wrong and a stress test only samples the
schedules that happen to occur:

  * `enter()` publishes with `seq_cst` and then re-reads the global epoch;
  * `exit()` publishes 0 with `release`.

The search enumerates every interleaving of one reader and one writer, including
every point at which a buffered release store may drain under x86 TSO. A
`seq_cst` store is modelled as globally visible at once, which is what `xchg`
does on x86-64; a release store may sit in the store buffer while the thread
executes younger loads (the StoreLoad reordering that the handshake exists for).

Expected result:

  seq_cst publish / seq_cst exit      safe
  seq_cst publish / release exit      safe   <- the production choice
  release publish / seq_cst exit      unsafe <- why enter() must stay seq_cst
  release publish / release exit      unsafe

Run it from CTest (`abix-rcu-tso-check`) or directly:

    python3 test/rcu/rcu_tso_check.py --header include/SKL/ABIX/RCU/Domain.h

The `--header` check keeps the model honest: it fails if the implementation no
longer uses the memory orders this file models.
"""

import argparse
import re
import sys

SEQ = "seq"
REL = "rel"


def explore(publish_mode, exit_mode):
    """Return the first unsafe trace, or None when every execution is safe.

    State: (reader pc, writer pc, G, S, reader store buffer, e, e2, old, freed,
    trace). The reader buffer holds `(address, value)` for the only address the
    reader stores to, S; it is FIFO because TSO preserves store order.
    """
    start = (0, 0, 1, 0, (), None, None, None, False, ())
    seen = set()
    stack = [start]

    while stack:
        rpc, wpc, G, S, buf, e, e2, old, freed, trace = stack.pop()
        key = (rpc, wpc, G, S, buf, e, e2, old, freed)
        if key in seen:
            continue
        seen.add(key)
        if len(trace) > 60:
            continue

        def push(nrpc, nwpc, nG, nS, nbuf, ne, ne2, nold, nfreed, action, _trace=trace):
            stack.append((nrpc, nwpc, nG, nS, nbuf, ne, ne2, nold, nfreed, _trace + (action,)))

        # Reader -------------------------------------------------------------
        if rpc == 0:  # R0: e = G
            push(1, wpc, G, S, buf, G, e2, old, freed, "R0 e=G")
        elif rpc == 1:  # R1: S = e
            if publish_mode == SEQ:
                push(2, wpc, G, e, buf, e, e2, old, freed, "R1 S=e (seq_cst)")
            else:
                push(2, wpc, G, S, buf + (e,), e, e2, old, freed, "R1 S=e (release, buffered)")
        elif rpc == 2:  # R2: e2 = G
            push(3, wpc, G, S, buf, e, G, old, freed, "R2 e2=G")
        elif rpc == 3:  # R3: retry or proceed
            if e2 != e:
                push(0, wpc, G, S, buf, None, None, old, freed, "R3 retry")
            else:
                push(4, wpc, G, S, buf, e, e2, old, freed, "R3 pass")
        elif rpc == 4:  # R4: protected access
            if freed and e is not None and e <= old:
                return trace + ("R4 ACCESS AFTER FREE",)
            push(5, wpc, G, S, buf, e, e2, old, freed, "R4 access")
        elif rpc == 5:  # R5: S = 0
            if exit_mode == SEQ:
                push(6, wpc, G, 0, buf, e, e2, old, freed, "R5 S=0 (seq_cst)")
            else:
                push(6, wpc, G, S, buf + (0,), e, e2, old, freed, "R5 S=0 (release, buffered)")

        # Writer -------------------------------------------------------------
        if wpc == 0:  # W0: old = G
            push(rpc, 1, G, S, buf, e, e2, G, freed, "W0 old=G")
        elif wpc == 1:  # W1: G = old + 1
            push(rpc, 2, old + 1, S, buf, e, e2, old, freed, "W1 G=old+1")
        elif wpc == 2:  # W2: scan S
            proven = S == 0 or S > old
            push(rpc, 3, G, S, buf, e, e2, old, freed, f"W2 scan S={S} proven={proven}")
        elif wpc == 3:  # W3: free or wait
            proven = S == 0 or S > old
            push(rpc, 4, G, S, buf, e, e2, old, freed or proven, "W3 free" if proven else "W3 wait")

        # Store-buffer drain -------------------------------------------------
        if buf:
            head, rest = buf[0], buf[1:]
            push(rpc, wpc, G, head, rest, e, e2, old, freed, f"flush S={head}")

    return None


CONFIGS = [
    ("seq_cst publish / seq_cst exit", SEQ, SEQ, False),
    ("seq_cst publish / release exit", SEQ, REL, False),
    ("release publish / seq_cst exit", REL, SEQ, True),
    ("release publish / release exit", REL, REL, True),
]


def check_header(path):
    """Fail if Domain.h no longer uses the memory orders this model checks."""
    with open(path, encoding="utf-8") as f:
        source = f.read()
    problems = []
    if not re.search(r"void\s+exit\(\)\s+noexcept\s*\{.*?util::store_release\(&t->epoch,\s*0ULL\)", source, re.S):
        problems.append("exit() is no longer a release store")
    if not re.search(r"bool\s+enter\(\)\s+noexcept", source):
        problems.append("enter() no longer reports whether it acquired a reader slot")
    if not re.search(r"util::store_seq_cst\(&t->epoch,\s*epoch\)", source):
        problems.append("enter() no longer publishes with store_seq_cst")
    for problem in problems:
        print(f"MISMATCH: {problem}", file=sys.stderr)
    return not problems


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--header", help="also verify the memory orders in this Domain.h")
    args = parser.parse_args()

    ok = True
    for name, publish, exit_mode, expect_unsafe in CONFIGS:
        trace = explore(publish, exit_mode)
        unsafe = trace is not None
        verdict = "ok" if unsafe == expect_unsafe else "MISMATCH"
        if unsafe != expect_unsafe:
            ok = False
        print(f"{name:34s} {'UNSAFE' if unsafe else 'SAFE':7s} {verdict}")
        if unsafe:
            print("    " + " -> ".join(trace))

    if args.header:
        ok = check_header(args.header) and ok

    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
