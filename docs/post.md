# Testing a DBC decoder against an independent implementation

canlint reads a DBC file, checks it against twelve rules and decodes CAN logs. Its unit tests all pass.
None of that answers the question a user actually has: on my database, does canlint produce the same
numbers as the tool I already trust? That is what a differential test measures, and it is the only
test that found a defect in code somebody had reviewed.

## Why not just write more unit tests

A unit test encodes what its author believed. For a decoder that belief is a hand-computed bit
pattern: eight bits at offset 4 of `0x12 0x34` are `0x41`, a Motorola signal walks down then jumps
fifteen bits, a signed 12-bit `0xFFF` is `-1`. They are good tests for code someone just wrote, and
weak against what actually breaks decoders: a construct you never considered, in a combination you
never generated.

The alternative is an **oracle**: a second, independent implementation. Both decode the same frame,
and the harness compares the answers. A disagreement means at least one is wrong, and is a fact you
can inspect. An agreement is weaker evidence — both could share a misreading — but no
self-written test can produce it.

## Generating frames: same bytes every run

A run is only useful if a reported mismatch can be reproduced, so the generator is deterministic.
Payload bytes come from `random.Random(seed)`; the generator's default and the published run both use
seed 42. There is no clock and no `os.urandom`. Timestamps start at `1700000000000000` µs and advance
by `10000` µs per frame. Messages are taken in DBC order; each round, every message gets a random
payload as long as its declared `length`. The generator writes `timestamp_us,id,data_hex` as CSV,
lowercase hex and no `0x` prefix — text the log reader must accept, so generation exercises the input
path. An extended frame is written as `frame_id | 0x80000000`, the encoding the DBC itself uses.

## The oracle, and the two settings that matter

`cantools` loads the same DBC and decodes each generated frame. `scaling=True` returns physical
values (`raw * factor + offset`); canlint also emits physical values, so raw integers would compare
unequal for every scaled signal. `decode_choices=False` returns numbers; with choices on, `cantools`
returns value-table labels such as `"Off"`, which canlint does not emit, and every named value would
look like a mismatch.

Frame lookup uses the same raw-id convention: a message is indexed under `frame_id | 0x80000000`
when it is extended. Mask it on one side only and every extended frame becomes an unknown id, which
reads as nothing to compare rather than as an error.

When `cantools` raises `DecodeError` — overlapping signals, bits past the payload, a multiplexer
value with no declared branch — the oracle records an empty signal map for that frame and keeps
going. The frame stays in the comparison; every signal canlint decoded is reported as
`expected=missing`. The oracle had no answer; canlint had one.

The comparison is numeric, not textual. Frames are keyed by `(timestamp, id)`, because one id repeats
and a missing frame would otherwise be hidden by a later one. Message name, signal-name set and each
value must match: within `1e-9` relative tolerance, or `1e-9` absolute when the expected value is
zero, where a relative tolerance would be zero too and every float rounding error would fail.

## Reading 36 / 14 / 8

The corpus is 58 standalone databases from commaai/opendbc, 200 frames each. Of those, 36 decode
identically, 14 disagree on at least one frame, and 8 cannot be loaded by `cantools` at all. The
eight are not canlint's failure: five use a standard frame id above 11 bits and three contain syntax
`cantools` rejects even with `strict=False`.

The 14 disagreeing files produce 2,178 mismatch lines, and every one is `expected=missing`. Behind
them are 208 frames where `cantools` raised `DecodeError`: 182 "unpacking failed" (overlapping
signals, or signal bits extending past the payload) and 26 "expected multiplexer id ..." (a selector
outside the declared branches). canlint decodes those frames under its own rules and reports the
overlap as `DBC0001` and the overrun as `DBC0002`. Three further lines come from `SG_MUL_VAL_`
extended multiplexing in `vw_pq.dbc`, a section canlint skips entirely.

No line reports a numeric delta. Wherever both implementations produced a value, they agreed within
`1e-9`. The disagreements are about *whether* to decode, not *which bits* — a difference a pass/fail
count hides, which is why the report lists every line.

## The bug the harness found

One file did produce `actual=missing`: canlint dropped a signal `cantools` decoded. The line is at
`vw_pq.dbc:394`:

```
SG_ MO2_Mp_Code m : 6|2@1+ (1,0) [0|3] "" Gateway
```

A bare lowercase `m` means the same as `M`: this signal is the multiplexor. canlint's parser accepted
`M` and `m<number>`, treated bare `m` as neither, and discarded the whole `SG_` line. `cantools`
accepted it. Three lines, all `actual=missing`, in one file — easy to dismiss as an oracle quirk.

The fix was two lines in the parser, not a tolerance or an exception list. The harness was left alone
and re-run; the published report holds 2,178 mismatch lines and every one is `expected=missing`, so
the three `actual=missing` lines above are gone. Bending the harness to accept the old behaviour would
have preserved a real defect and destroyed the evidence for it.

## What the harness cannot see

The tolerance is a blind spot by construction: a difference smaller than `1e-9` relative passes, so a
factor applied at the wrong point in a chain of multiplications can hide inside it. Larger: decoded
values are doubles, so a raw integer above 2^53 loses its low bits, and the comparison converts both
to double. A 56-bit value of `46,787,904,642,420,106` prints as `46787904642420104`; the harness
calls that agreement.

Extended multiplexing is outside the comparison. `SG_MUL_VAL_` is skipped with a `DBC0100` notice, so
any frame whose signal set depends on an extended range is compared on the signals canlint happened
to parse. The three `vw_pq.dbc` lines are the visible edge of that gap, not its size.

Nor can the harness see a bug both implementations share. It sees only frames it generated: random
payloads, 200 per file, no real bus traffic, no checksums, no state between frames. Random bytes
rarely form a plausible sequence, so an error that only appears on realistic data — a slowly changing
counter, a selector that stays in one branch — may never be triggered. And 2,178 lines of "the oracle
refused this frame" are not proofs that canlint is right; they are places where the two tools apply
different policies.

## What I would do differently

Run the corpus harness before freezing the rule set. The mux-aware overlap rule and the Classic-CAN
start-bit bound were both changed because 58 real databases disagreed with the brief, and both
changes were cheaper before tests asserted the wrong behaviour.

Pin the oracle version: `cantools` 39.4.13 produced these numbers, and a release that changes
`DecodeError` behaviour would move the counts without canlint changing.

Fail when the harness compares nothing. That bug existed: a run where every file was skipped exited
0 and looked green. It is fixed, but the lesson generalises: a suite's worst failure mode is passing
because it did no work.
