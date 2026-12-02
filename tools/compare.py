#!/usr/bin/env python3
"""Compare cantools expected JSONL with canlint actual JSONL.

Frames are keyed by (timestamp, id). A frame must have the same message name and the same set of
signal names, and every value must agree within `--tolerance` (relative, absolute when the
expected value is zero). Any difference prints one line and makes the command exit 1.
"""

import argparse
import json
import math
import sys


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--expected", required=True, help="oracle.py output")
    parser.add_argument("--actual", required=True, help="canlint decode output")
    parser.add_argument("--tolerance", type=float, default=1e-9, help="relative tolerance")
    parser.add_argument("--report", help="also write the mismatch lines to this file")
    return parser.parse_args()


def load(path: str):
    entries = {}
    order = []
    with open(path, encoding="utf-8") as source:
        for lineno, line in enumerate(source, start=1):
            if not line.strip():
                continue
            try:
                record = json.loads(line)
                key = (record["t"], record["id"])
                record["msg"], record["sig"]
            except (json.JSONDecodeError, KeyError, TypeError) as exc:
                raise SystemExit(f"compare: {path}:{lineno}: {exc}") from exc
            if key not in entries:
                order.append(key)
            entries[key] = record
    return entries, order


def is_number(value) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def values_match(expected, actual, tolerance: float) -> bool:
    if not is_number(expected) or not is_number(actual):
        return expected == actual
    want = float(expected)
    got = float(actual)
    if math.isnan(want) or math.isnan(got):
        return math.isnan(want) and math.isnan(got)
    if math.isinf(want) or math.isinf(got):
        return want == got
    delta = abs(got - want)
    if want == 0.0:
        return delta <= tolerance
    return delta <= tolerance * abs(want)


def show(value) -> str:
    if value is None:
        return "missing"
    if isinstance(value, float):
        return repr(value)
    return str(value)


def delta(expected, actual):
    if not is_number(expected) or not is_number(actual):
        return "n/a"
    return repr(float(actual) - float(expected))


def compare_frame(key, expected, actual, tolerance: float) -> list[str]:
    timestamp, raw_id = key
    if expected is None:
        return [f"t={timestamp} id={raw_id} frame expected=absent actual=present delta=n/a"]
    if actual is None:
        return [f"t={timestamp} id={raw_id} frame expected=present actual=absent delta=n/a"]

    problems = []
    if expected["msg"] != actual["msg"]:
        problems.append(
            f"id={raw_id} msg expected={expected['msg']} actual={actual['msg']} delta=n/a"
        )

    want = expected["sig"]
    got = actual["sig"]
    for name, value in want.items():
        if name not in got:
            problems.append(
                f"id={raw_id} sig={name} expected={show(value)} actual=missing delta=n/a"
            )
        elif not values_match(value, got[name], tolerance):
            problems.append(
                f"id={raw_id} sig={name} expected={show(value)}"
                f" actual={show(got[name])} delta={delta(value, got[name])}"
            )
    for name, value in got.items():
        if name not in want:
            problems.append(
                f"id={raw_id} sig={name} expected=missing actual={show(value)} delta=n/a"
            )
    return problems


def main() -> int:
    args = parse_args()
    expected, order = load(args.expected)
    actual, actual_order = load(args.actual)

    keys = list(order)
    keys.extend(key for key in actual_order if key not in expected)
    compared = sum(1 for key in keys if key in expected and key in actual)

    problems = []
    for key in keys:
        problems.extend(
            compare_frame(key, expected.get(key), actual.get(key), args.tolerance)
        )

    for line in problems:
        print(line)
    if args.report:
        with open(args.report, "w", encoding="utf-8", newline="\n") as out:
            out.write("\n".join(problems) + ("\n" if problems else "no mismatches\n"))

    print(f"compared {compared} frames, {len(problems)} mismatches", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
