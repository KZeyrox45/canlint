"""Guard-rail checks for tests/differential/run.py.

Run with the tool venv: `.venv-tools\\Scripts\\python.exe -m unittest tests/differential/test_run.py`.
"""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RUN = Path(__file__).with_name("run.py")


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


if __name__ == "__main__":
    unittest.main()
