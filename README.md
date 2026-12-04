# canlint

[![CI](https://github.com/KZeyrox45/canlint/actions/workflows/ci.yml/badge.svg)](https://github.com/KZeyrox45/canlint/actions/workflows/ci.yml)
[![Differential](https://github.com/KZeyrox45/canlint/actions/workflows/differential.yml/badge.svg)](https://github.com/KZeyrox45/canlint/actions/workflows/differential.yml)

canlint is a command-line linter and streaming decoder for DBC (CAN database) files, written in
C++20 with no third-party runtime dependency. It checks a database against twelve named rules,
decodes candump and CSV logs to JSON lines one frame at a time, and reports its own decode
throughput and peak RSS.

## What it does not do

- **DBC fragments.** It reads a complete database with at least one `BO_` message. The
  `generator/*.dbc` files in the corpus are message-block fragments, not databases, and are not
  supported.
- **CAN FD payloads above 64 bytes.** A message longer than 64 bytes is reported as `DBC0009`, and a
  log line carrying more than 64 bytes is rejected as a malformed line. There is no 128-byte frame
  support.
- **J1939 semantics.** PGN, priority and transport-protocol handling are not modelled; a J1939
  database is read as plain 29-bit CAN ids.
- **Vendor extensions.** Any section the parser does not know — `CM_`, `BA_`, `BA_DEF_`,
  `SIG_GROUP_`, `SG_MUL_VAL_`, `VAL_TABLE_` and the rest — is skipped with a `DBC0100` notice.
  Extended multiplexing ranges (`SG_MUL_VAL_`) are not honoured, only the `M` and `m<value>` tags.
- **Bus I/O, checksums, DBC writing.** It does not open a CAN interface, validate checksums or rolling
  counters, or write a DBC back.

## Build

Requires CMake 3.25+ and a C++20 compiler. GoogleTest is fetched with `FetchContent` at configure
time for the test build only; the `canlint` binary links no third-party runtime library and never
touches the network.

```sh
cmake -B build -DCANLINT_WERROR=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug
```

Warnings are always on (`/W4` on MSVC, `-Wall -Wextra -Wpedantic -Wconversion` elsewhere);
`-DCANLINT_WERROR=ON` turns them into errors, as CI does. On Windows the Visual Studio generator puts
the binary in `build\Debug\canlint.exe` and ctest needs `-C Debug`. On a single-config generator use
`-DCMAKE_BUILD_TYPE=Release` and drop `-C Debug` from the build and test commands.

```
100% tests passed out of 103
```

## Corpus

The commands below read DBC files from `corpus/`, which is not committed. The 58 standalone databases
come from [commaai/opendbc](https://github.com/commaai/opendbc):

```sh
git clone --depth 1 --filter=blob:none --sparse https://github.com/commaai/opendbc.git corpus/opendbc
git -C corpus/opendbc sparse-checkout set opendbc/dbc
```

## Usage

```
usage: canlint <lint|decode|bench> <dbc-path> [log-path]

commands:
  lint    report problems in a DBC file
  decode  decode a CAN log using a DBC file
  bench   measure streaming decode throughput

lint also accepts --json to print the report as JSON.
bench also accepts --frames N (default 1000000).
decode and bench print rule diagnostics to stderr but still exit 0.
```

An unknown command, a missing argument or an unreadable file exits 2. `decode` and `bench` print
rule diagnostics to stderr without failing, so a streaming run is never interrupted by a lint
finding; `lint` is the command whose exit code reports rule violations.

### lint

```sh
build\Debug\canlint.exe lint corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc
```

```
corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc:4: warning DBC0100 skipping unsupported section 'NS_'
corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc:34: warning DBC0100 skipping unsupported section 'BS_'
corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc:36: warning DBC0100 skipping unsupported section 'BU_'
…
```

That file yields 21 diagnostics, all `DBC0100` notices for sections canlint does not read (26
messages and 78 signals were still parsed), so it exits 0. A DBC file with at least one error exits
1; warnings alone exit 0. `build\Debug\canlint.exe lint examples\hostile.dbc` on the 14-line file in
this repo prints three errors and one skipped line:

```
examples\hostile.dbc:4: warning DBC0100 malformed SG_ line, skipped
examples\hostile.dbc:7: error DBC0002 message 'EVIL_LONG', signal 'BIT' extends past the 64-byte payload
examples\hostile.dbc:11: error DBC0004 message 'DUP', signal 'A' reuses the name of an earlier signal
examples\hostile.dbc:14: error DBC0010 message 'EMPTY', signal 'Z' has size 0
```

The warning is the `1e999` factor on line 4: the value overflows to infinity, so the `SG_` line is
rejected rather than decoded.

`--json` goes after the DBC path and prints the same report as one line, for a CI job that would
rather parse than grep:

```sh
build\Debug\canlint.exe lint corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc --json
```

```
{"messages":26,"signals":78,"diagnostics":[{"code":"DBC0100","severity":"warning","line":4,"message":"skipping unsupported section 'NS_'"},…
```

### decode

```sh
build\Debug\canlint.exe decode corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc examples\demo.log
```

```
{"t":1700000000123456,"id":180,"msg":"SPEED","sig":{"CHECKSUM":0,"SPEED":62,"ENCODER":0}}
{"t":1700000000133456,"id":180,"msg":"SPEED","sig":{"CHECKSUM":0,"SPEED":31,"ENCODER":0}}
{"t":1700000000143456,"id":166,"msg":"BRAKE","sig":{"BRAKE_AMOUNT":10,"BRAKE_PEDAL":30}}
decoded 4 frames, 0 skipped lines, 1 unknown ids
```

One JSON object per frame on stdout; the counts go to stderr. Malformed log lines are counted in
`skipped lines` and never abort the stream. Rule diagnostics also go to stderr in the same format as
`lint`, but `decode` still exits 0. The log is candump `-L` format `(timestamp) iface ID#HEX` or CSV
with the header `timestamp_us,id,data_hex`; `examples/demo.log` holds four frames, and the fourth id
`7FF` is not in this DBC, so it prints no JSON object.

### bench

```sh
build\Debug\canlint.exe bench corpus\opendbc\opendbc\dbc\toyota_prius_2010_pt.dbc --frames 200000
```

```
frames=200000 seconds=2.727 frames_per_second=73336.4 peak_rss_kb=5140
```

MSVC build, same binary for every row. Timed region: frame generation, id lookup, mux
selection, bit extraction, scaling and the whole JSON line; parsing the DBC and reading peak RSS sit
outside the timer. Messages with length 0 or above 64 bytes are skipped before the loop: they have
no frame to measure.

Release build (`build-release\Release\canlint.exe`), measured 2026-12-04:

| frames | seconds | frames/s | measured as | peak RSS |
| --- | --- | --- | --- | --- |
| 200,000 | 0.550 | 363,340.1 | (burst) | 5,084 KB |
| 1,000,000 | 2.769 | 361,099.7 | (sustained) | 4,504 KB |

Debug build (`build\Debug\canlint.exe`), measured 2026-12-02 and 2026-12-03:

| frames | seconds | frames/s | measured as | peak RSS |
| --- | --- | --- | --- | --- |
| 200,000 | 2.727 | 73,336.4 | (burst) | 5,140 KB |
| 600,000 | 14.155 | 42,389.0 | (sustained) | 5,136 KB |
| 1,000,000 | 25.670 | 38,955.8 | (sustained) | 5,124 KB |
| 1,000,000 | 26.542 | 37,675.7 | (sustained) | 5,144 KB |

The 200,000-frame runs are bursts: they finish before the CPU settles. The Debug long rows were
re-measured on 2026-12-03 and land at 37.7k–42.4k frames/s on this laptop. Absolute numbers move with
machine load and with build configuration: the same Debug binary measured 29.8k–31.0k frames/s in an
earlier session, and the Release build is roughly 9x faster than Debug. Peak RSS stays flat across
frame counts, which is what the streaming design is for.

## Rules

Codes are stable and meant to be grepped in CI logs. `DBC0005`, `DBC0008` and `DBC0011` are
warnings; the other nine are errors. `DBC0100` (unsupported or malformed line, skipped) and
`DBC0101` (unknown `SIG_VALTYPE_` target) are parse notices and never fail a run on their own.

| code | severity | rule |
| --- | --- | --- |
| DBC0001 | error | two signals in one frame occupy the same bit; different values under one multiplexor do not collide |
| DBC0002 | error | a signal's bits extend past the end of the payload |
| DBC0003 | error | two messages use the same CAN id |
| DBC0004 | error | two signals in one message share a name |
| DBC0005 | warning | a multiplexor with no muxed signal, or muxed signals with no multiplexor |
| DBC0006 | error | start bit above 63 in a frame of at most 8 bytes, or a signal wider than 64 bits |
| DBC0007 | error | a signal has factor 0 |
| DBC0008 | warning | `VAL_` names a message or signal that does not exist |
| DBC0009 | error | a message is longer than 64 bytes |
| DBC0010 | error | a signal has size 0 |
| DBC0011 | warning | a signal's mux value is not representable by the multiplexor's signal width |
| DBC0012 | error | `valtype` 1 or 2 (float, double) on a signal that is not 32 or 64 bits wide |

## Differential test against cantools

```sh
.venv-tools\Scripts\python.exe tests\differential\run.py --corpus corpus\opendbc\opendbc\dbc --frames 200 --canlint build\Debug\canlint.exe --report report\disagreements.md
```

```
run: 8 file(s) skipped (cantools cannot load)
run: 58 file(s), 2178 mismatch line(s); report: report\disagreements.md
```

Those 2,178 mismatches are the known, reviewed state of the corpus. The scheduled workflow passes
`--allow-known tests\differential\known_mismatches.txt`, a checked-in per-file count generated from
this run. With a baseline the harness fails only when a dirty file's count changes, a dirty file is
missing from the baseline, or a listed file is no longer compared; a new file that decodes cleanly
does not fail. Without `--allow-known`, any mismatch still fails, as before.

Of 58 files, 36 decode identically, 14 disagree on at least one frame, and 8 cannot be loaded by
cantools at all. All 2,178 disagreement lines are `expected=missing`: in 208 frames cantools raised
`DecodeError` and decodes nothing — 182 "unpacking failed" (overlapping signals, or signal bits past
the payload) and 26 "expected multiplexer id …" (a selector outside the declared branches) — while
canlint decodes those frames under its own rules, reporting overlap as `DBC0001` and bits past the
payload as `DBC0002`. Three further lines come from `SG_MUL_VAL_` extended multiplexing in
`vw_pq.dbc`, a section canlint skips. No line reports a numeric delta. The 8 unloadable files are 5
whose standard frame id exceeds 11 bits and 3 with syntax errors; every file and every line is listed
in [`report/disagreements.md`](report/disagreements.md), whose published copy records the date and
commit of the run. Re-running the command above rewrites that file from the harness's own output,
which carries neither.

## Limitations

- Decoded signal values are doubles. A raw integer above 2^53 loses its low bits: a 56-bit value of
  46,787,904,642,420,106 prints as `46787904642420104`. The differential comparison converts both
  sides to double, so it cannot see this difference.
- Non-finite decoded values are omitted from the JSON object instead of being written as `null` or
  `NaN`; a mux selector that matches no branch leaves only the untagged signals in the frame.
- Peak RSS is implemented for Windows, Linux and macOS, but only the Windows branch has been run.
- candump timestamps with more than 6 fractional digits are rejected whole: a nanosecond log reads as
  100% skipped lines.
- The throughput numbers above are a Debug build on one laptop; they are not a portable claim.

## Licence

The corpus files come from commaai/opendbc, MIT licence, copyright Comma.ai, Inc. They are not
redistributed here: `corpus/` is gitignored and fetched by the commands above.
