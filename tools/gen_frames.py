#!/usr/bin/env python3
"""Generate deterministic random frames for every message in a DBC file.

Output is the CSV format canlint's decode command reads:

    timestamp_us,id,data_hex
    1700000000000000,1a2,deadbeef

Messages are taken in DBC order and get one random payload per round; `--frames` caps the total
number of frames written, so a large DBC is covered message by message in its own order. Ids are
the raw DBC ids: extended frames keep the 0x80000000 flag bit the parser does not mask.
"""

import argparse
import random
import sys

import cantools

START_TIMESTAMP_US = 1700000000000000
STEP_US = 10000

# run.py treats this exit code as "cantools cannot load the DBC". No other path returns it, so a
# generator failure can never be mistaken for a skip.
EXIT_LOAD_FAILED = 3

# The opendbc corpus contains DBCs with overlapping signals and out-of-range values that cantools
# rejects in strict mode. Non-strict loading keeps those files comparable; decoding still applies
# the same checks and raises DecodeError where it must.
LOAD_KWARGS = {"strict": False}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dbc", required=True, help="DBC file to take messages from")
    parser.add_argument("--seed", type=int, default=42, help="random seed (default: 42)")
    parser.add_argument("--frames", type=int, default=200, help="maximum frames to write")
    parser.add_argument("--out", required=True, help="frame CSV to write")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if args.frames < 0:
        print("gen_frames: --frames must be non-negative", file=sys.stderr)
        return 2

    try:
        database = cantools.database.load_file(args.dbc, **LOAD_KWARGS)
    except Exception as exc:  # cantools raises several unrelated parse errors
        print(f"gen_frames: cannot load {args.dbc}: {exc}", file=sys.stderr)
        return EXIT_LOAD_FAILED

    messages = [message for message in database.messages if 0 < message.length <= 64]
    skipped = len(database.messages) - len(messages)

    rng = random.Random(args.seed)
    timestamp = START_TIMESTAMP_US
    rows = ["timestamp_us,id,data_hex"]
    written = 0
    while written < args.frames and messages:
        for message in messages:
            if written >= args.frames:
                break
            payload = bytes(rng.getrandbits(8) for _ in range(message.length))
            raw_id = message.frame_id
            if message.is_extended_frame:
                raw_id |= 0x80000000
            rows.append(f"{timestamp},{raw_id:x},{payload.hex()}")
            timestamp += STEP_US
            written += 1

    with open(args.out, "w", encoding="utf-8", newline="\n") as out:
        out.write("\n".join(rows) + "\n")

    print(
        f"gen_frames: wrote {written} frame(s) from {len(messages)} message(s)"
        f", skipped {skipped}",
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
