"""Guard-rail checks for tests/differential/run.py.

Run with the tool venv: `.venv-tools\\Scripts\\python.exe -m unittest tests/differential/test_run.py`.
"""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RUN = Path(__file__).with_name("run.py")
FIXTURES = Path(__file__).resolve().parents[1] / "fixtures"


def find_canlint():
    for relative in ("build/Debug/canlint.exe", "build/canlint", "build/Debug/canlint"):
        candidate = RUN.resolve().parents[2] / relative
        if candidate.exists():
            return str(candidate)
    return None


class NothingComparedTest(unittest.TestCase):
    def test_only_unloadable_corpus_exits_nonzero(self):
        with tempfile.TemporaryDirectory() as tmp:
            corpus = Path(tmp) / "corpus"
            corpus.mkdir()
            (corpus / "broken.dbc").write_text("this is not a DBC\n", encoding="utf-8")
            report = Path(tmp) / "report.md"
            result = subprocess.run(
                [
                    sys.executable,
                    str(RUN),
                    "--corpus",
                    str(corpus),
                    "--frames",
                    "5",
                    # Never invoked: the only DBC fails to load before decode starts.
                    "--canlint",
                    sys.executable,
                    "--report",
                    str(report),
                ],
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
            )

            self.assertNotEqual(result.returncode, 0, result.stderr)
            self.assertIn("nothing was compared", result.stderr)
            self.assertIn("1 file(s) skipped", result.stderr)
            self.assertTrue(report.exists())

    def test_zero_frames_exits_nonzero(self):
        canlint = find_canlint()
        if canlint is None:
            self.skipTest("canlint binary not built")

        with tempfile.TemporaryDirectory() as tmp:
            corpus = Path(tmp) / "corpus"
            corpus.mkdir()
            shutil.copyfile(FIXTURES / "minimal.dbc", corpus / "minimal.dbc")
            report = Path(tmp) / "report.md"
            result = subprocess.run(
                [
                    sys.executable,
                    str(RUN),
                    "--corpus",
                    str(corpus),
                    "--frames",
                    "0",
                    "--canlint",
                    canlint,
                    "--report",
                    str(report),
                ],
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
            )

            self.assertNotEqual(result.returncode, 0, result.stderr)
            self.assertIn("nothing was compared", result.stderr)


class AllowKnownTest(unittest.TestCase):
    def run_with_baseline(self, tmp, canlint, baseline_text):
        corpus = Path(tmp) / "corpus"
        corpus.mkdir()
        shutil.copyfile(FIXTURES / "minimal.dbc", corpus / "minimal.dbc")
        baseline = Path(tmp) / "known.txt"
        baseline.write_text(baseline_text, encoding="utf-8", newline="\n")
        return subprocess.run(
            [
                sys.executable,
                str(RUN),
                "--corpus",
                str(corpus),
                "--frames",
                "5",
                "--canlint",
                canlint,
                "--allow-known",
                str(baseline),
                "--report",
                str(Path(tmp) / "report.md"),
            ],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )

    def test_baseline_match_passes_and_drift_fails(self):
        canlint = find_canlint()
        if canlint is None:
            self.skipTest("canlint binary not built")

        with tempfile.TemporaryDirectory() as tmp:
            match = self.run_with_baseline(tmp, canlint, "minimal.dbc 0\n")
            self.assertEqual(match.returncode, 0, match.stderr)

        with tempfile.TemporaryDirectory() as tmp:
            drift = self.run_with_baseline(tmp, canlint, "minimal.dbc 5\n")
            self.assertNotEqual(drift.returncode, 0, drift.stderr)
            self.assertIn("expected 5 known mismatches, got 0", drift.stderr)


if __name__ == "__main__":
    unittest.main()
