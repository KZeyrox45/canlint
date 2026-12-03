#!/usr/bin/env python3
"""Run the differential harness over a directory of DBC files.

For every *.dbc directly under --corpus: generate frames, decode them with cantools and with
canlint, then compare the two JSONL streams. One table row per file; a markdown summary is
written to --report. Exit 1 when any file disagrees, canlint fails, nothing was compared, or
(with --allow-known) the per-file mismatch counts drift from the baseline. A DBC cantools cannot
load is reported as skipped, not as a mismatch.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
TOOLS = REPO_ROOT / "tools"
SUMMARY = re.compile(r"compared (\d+) frames, (\d+) mismatches")

# gen_frames.py returns this only when cantools cannot load the DBC.
EXIT_LOAD_FAILED = 3


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--corpus", required=True, help="directory with *.dbc files")
    parser.add_argument("--frames", type=int, default=200, help="frames per file")
    parser.add_argument("--canlint", help="canlint binary (default: build/Debug/canlint.exe)")
    parser.add_argument(
        "--allow-known",
        help="baseline of per-file mismatch counts; fail only when they drift",
    )
    parser.add_argument(
        "--report",
        default="report/disagreements.md",
        help="markdown summary path (default: report/disagreements.md)",
    )
    return parser.parse_args()


def tool_python() -> str:
    """Prefer the local tool venv; CI installs cantools into sys.executable."""
    venv = REPO_ROOT / ".venv-tools"
    candidate = venv / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    return str(candidate) if candidate.exists() else sys.executable


def default_canlint() -> str:
    for relative in ("build/Debug/canlint.exe", "build/canlint", "build/Debug/canlint"):
        candidate = REPO_ROOT / relative
        if candidate.exists():
            return str(candidate)
    return "canlint"


def run(command: list[str], **kwargs) -> subprocess.CompletedProcess:
    return subprocess.run(command, text=True, encoding="utf-8", errors="replace", **kwargs)


def count_frames(path: Path) -> int:
    with open(path, encoding="utf-8") as source:
        return max(0, sum(1 for line in source if line.strip()) - 1)


def last_error(label: str, result: subprocess.CompletedProcess) -> str:
    detail = (result.stderr or result.stdout or "").strip().splitlines()
    tail = " / ".join(detail[-3:]) if detail else f"exit {result.returncode}"
    return f"{label} failed: {tail}"


def main() -> int:
    args = parse_args()
    corpus = Path(args.corpus)
    if not corpus.is_dir():
        print(f"run: corpus directory not found: {corpus}", file=sys.stderr)
        return 2

    dbcs = sorted(path for path in corpus.glob("*.dbc") if path.is_file())
    if not dbcs:
        print(f"run: no *.dbc files directly under {corpus}", file=sys.stderr)
        return 2

    python = tool_python()
    canlint = args.canlint or default_canlint()
    if os.sep in canlint and not Path(canlint).exists():
        print(f"run: canlint binary not found: {canlint}", file=sys.stderr)
        return 2
    canlint_display = os.path.relpath(canlint, REPO_ROOT) if os.sep in canlint else canlint

    rows = []
    details = []
    skipped = []
    errors = []

    with tempfile.TemporaryDirectory(prefix="canlint-diff-") as tmp:
        tmpdir = Path(tmp)
        for dbc in dbcs:
            frames = tmpdir / f"{dbc.stem}.frames.csv"
            expected = tmpdir / f"{dbc.stem}.expected.jsonl"
            actual = tmpdir / f"{dbc.stem}.actual.jsonl"

            generated = run(
                [
                    python,
                    str(TOOLS / "gen_frames.py"),
                    "--dbc",
                    str(dbc),
                    "--seed",
                    "42",
                    "--frames",
                    str(args.frames),
                    "--out",
                    str(frames),
                ],
                capture_output=True,
            )
            if generated.returncode != 0:
                message = last_error("gen_frames.py", generated)
                if generated.returncode == EXIT_LOAD_FAILED:
                    skipped.append(f"{dbc.name}: {message}")
                    rows.append({"name": dbc.name, "frames": 0, "compared": 0,
                                 "mismatches": 0, "status": "skipped"})
                else:
                    errors.append(f"{dbc.name}: {message}")
                    rows.append({"name": dbc.name, "frames": 0, "compared": 0,
                                 "mismatches": 0, "status": "error"})
                continue

            frame_count = count_frames(frames)
            oracle = run(
                [
                    python,
                    str(TOOLS / "oracle.py"),
                    "--dbc",
                    str(dbc),
                    "--frames",
                    str(frames),
                    "--out",
                    str(expected),
                ],
                capture_output=True,
            )
            if oracle.returncode != 0:
                errors.append(f"{dbc.name}: {last_error('oracle.py', oracle)}")
                rows.append({"name": dbc.name, "frames": frame_count, "compared": 0,
                             "mismatches": 0, "status": "error"})
                continue

            with open(actual, "wb") as decoded:
                decoded_run = run(
                    [canlint, "decode", str(dbc), str(frames)],
                    stdout=decoded,
                    stderr=subprocess.PIPE,
                )
            if decoded_run.returncode != 0:
                errors.append(f"{dbc.name}: {last_error('canlint decode', decoded_run)}")
                rows.append({"name": dbc.name, "frames": frame_count, "compared": 0,
                             "mismatches": 0, "status": "error"})
                continue

            compared = run(
                [
                    python,
                    str(TOOLS / "compare.py"),
                    "--expected",
                    str(expected),
                    "--actual",
                    str(actual),
                ],
                capture_output=True,
            )
            # A non-zero exit without a summary is a crash in compare.py, not a mismatch count.
            match = SUMMARY.search(compared.stderr or "")
            if match is None:
                errors.append(f"{dbc.name}: {last_error('compare.py', compared)}")
                rows.append({"name": dbc.name, "frames": frame_count, "compared": 0,
                             "mismatches": 0, "status": "error"})
                continue
            compared_frames = int(match.group(1))
            mismatches = int(match.group(2))
            rows.append({"name": dbc.name, "frames": frame_count, "compared": compared_frames,
                         "mismatches": mismatches, "status": "ok"})
            if compared.stdout.strip():
                details.append((dbc.name, compared.stdout.strip().splitlines()))

    print("file | frames | compared | mismatches")
    for row in rows:
        shown = "-" if row["status"] != "ok" else str(row["mismatches"])
        print(f"{row['name']} | {row['frames']} | {row['compared']} | {shown}")

    report = Path(args.report)
    report.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "# Differential test report",
        "",
        f"Corpus: `{corpus}`",
        f"Frames per file: {args.frames}",
        f"canlint: `{canlint_display}`",
        "",
        "| file | frames | compared | mismatches |",
        "| --- | --- | --- | --- |",
    ]
    for row in rows:
        shown = "-" if row["status"] != "ok" else str(row["mismatches"])
        lines.append(f"| {row['name']} | {row['frames']} | {row['compared']} | {shown} |")

    lines.extend(["", "## Disagreements", ""])
    if details:
        for name, problems in details:
            lines.append(f"### {name}")
            lines.append("")
            lines.extend(f"- `{problem}`" for problem in problems)
            lines.append("")
    else:
        lines.append("None.")
        lines.append("")

    if skipped:
        lines.extend(["## Skipped (cantools cannot load the DBC)", ""])
        lines.extend(f"- {item}" for item in skipped)
        lines.append("")
    if errors:
        lines.extend(["## Errors", ""])
        lines.extend(f"- {error}" for error in errors)
        lines.append("")
    report.write_text("\n".join(lines), encoding="utf-8", newline="\n")

    # With a baseline, only drift matters: a new or changed dirty file, or a known one that moved.
    baseline_problems = []
    if args.allow_known:
        baseline_path = Path(args.allow_known)
        if not baseline_path.is_file():
            print(f"run: baseline not found: {baseline_path}", file=sys.stderr)
            return 2
        known = {}
        for raw in baseline_path.read_text(encoding="utf-8").splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            name, _, count = line.rpartition(" ")
            if not name or not count.isdigit():
                print(f"run: malformed baseline line: {raw!r}", file=sys.stderr)
                return 2
            known[name] = int(count)
        run_counts = {row["name"]: row["mismatches"] for row in rows if row["status"] == "ok"}
        for name, count in sorted(run_counts.items()):
            if count == 0:
                if known.get(name, 0) != 0:
                    baseline_problems.append(
                        f"{name}: expected {known[name]} known mismatches, got 0"
                    )
                continue
            if name not in known:
                baseline_problems.append(
                    f"{name}: {count} mismatches and is not in {baseline_path}"
                )
            elif known[name] != count:
                baseline_problems.append(
                    f"{name}: expected {known[name]} known mismatches, got {count}"
                )
        for name in sorted(known):
            if name not in run_counts:
                baseline_problems.append(f"{name}: listed in {baseline_path} but not compared")

    mismatched = sum(row["mismatches"] for row in rows if row["status"] == "ok")
    if skipped:
        print(f"run: {len(skipped)} file(s) skipped (cantools cannot load)", file=sys.stderr)
    if errors:
        print(f"run: {len(errors)} file(s) failed to run", file=sys.stderr)
    print(
        f"run: {len(dbcs)} file(s), {mismatched} mismatch line(s); report: {report}",
        file=sys.stderr,
    )
    if not any(row["status"] == "ok" and row["compared"] > 0 for row in rows):
        print("run: nothing was compared: no DBC produced a decoded frame", file=sys.stderr)
        return 1
    for problem in baseline_problems:
        print(f"run: {problem}", file=sys.stderr)
    if baseline_problems:
        print(f"run: {len(baseline_problems)} deviation(s) from {args.allow_known}",
              file=sys.stderr)
    if errors:
        return 1
    if args.allow_known:
        return 1 if baseline_problems else 0
    return 1 if mismatched else 0


if __name__ == "__main__":
    sys.exit(main())
