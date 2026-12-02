#!/usr/bin/env python3
"""Decode a frame CSV with cantools and write the JSONL canlint must reproduce.

Each line is:

    {"t":<us>,"id":<id>,"msg":"<name>","sig":{"<name>":<number>,...}}

A frame cantools refuses to decode is written with an empty signal object and counted, so the
comparison still sees the frame instead of losing it.
"""

import argparse
import csv
import json
import sys

import cantools
from cantools.database.errors import DecodeError

EXPECTED_HEADER = ["timestamp_us", "id", "data_hex"]

# Same loader settings as gen_frames.py: the corpus contains DBCs that strict mode rejects.
LOAD_KWARGS = {"strict": False}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dbc", required=True, help="DBC file used for decoding")
    parser.add_argument("--frames", required=True, help="frame CSV produced by gen_frames.py")
    parser.add_argument("--out", required=True, help="expected JSONL to write")
    return parser.parse_args()


def read_frames(path: str):
    with open(path, newline="", encoding="utf-8") as source:
        reader = csv.reader(source)
        header = next(reader, None)
        if header != EXPECTED_HEADER:
            raise SystemExit(f"oracle: {path}: unexpected header {header!r}")
        for row in reader:
            if not row:
                continue
            if len(row) != 3:
                raise SystemExit(f"oracle: {path}: malformed row {row!r}")
            yield int(row[0]), int(row[1], 16), bytes.fromhex(row[2])


def main() -> int:
    args = parse_args()
    try:
        database = cantools.database.load_file(args.dbc, **LOAD_KWARGS)
    except Exception as exc:  # cantools raises several unrelated parse errors
        print(f"oracle: cannot load {args.dbc}: {exc}", file=sys.stderr)
        return 1

    by_id = {}
    for message in database.messages:
        raw_id = message.frame_id
        if message.is_extended_frame:
            raw_id |= 0x80000000
        by_id[raw_id] = message

    decode_errors = 0
    written = 0
    with open(args.out, "w", encoding="utf-8", newline="\n") as out:
        for timestamp, raw_id, data in read_frames(args.frames):
            message = by_id.get(raw_id)
            if message is None:
                raise SystemExit(f"oracle: frame id {raw_id:x} is not in {args.dbc}")
            try:
                values = message.decode(data, decode_choices=False, scaling=True)
            except DecodeError:
                values = {}
                decode_errors += 1
            record = {"t": timestamp, "id": raw_id, "msg": message.name, "sig": values}
            out.write(json.dumps(record, separators=(",", ":")) + "\n")
            written += 1

    print(
        f"oracle: wrote {written} frame(s), {decode_errors} cantools decode error(s)",
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
