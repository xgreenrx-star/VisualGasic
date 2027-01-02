import contextlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import run_canvas_contracts


class CanvasContractTests(unittest.TestCase):
    def run_fixture(self, output, code=0, timeout=False, capture=False):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            suite = root / "test_suite"
            suite.mkdir()
            (suite / "test_fixture_canvas.vg").write_text(
                'Check("DrawRect/filled", True)\n', encoding="utf-8")
            godot = root / "godot"
            godot.touch()
            godot.chmod(0o700)
            report = root / "report.json"
            args = ["run_canvas_contracts.py", "--project", str(root),
                    "--godot", str(godot), "--report", str(report)]
            if capture:
                args.extend(["--capture-dir", str(root / "captures")])
            effect = subprocess.TimeoutExpired("godot", 30, output=b"partial\n") if timeout else None
            with patch.object(sys, "argv", args), patch.dict(os.environ, {
                "VG_FORCE_AST": "old", "VG_JIT": "old",
            }), patch("run_canvas_contracts.subprocess.run",
                      return_value=subprocess.CompletedProcess([], code, stdout=output),
                      side_effect=effect) as run, contextlib.redirect_stdout(io.StringIO()):
                status = run_canvas_contracts.main()
            self.assertTrue(report.is_file())
            saved = json.loads(report.read_text(encoding="utf-8"))
            self.assertEqual(saved["modes"], list(run_canvas_contracts.MODES))
            self.assertEqual(len(saved["runs"]), 4)
            self.assertEqual(saved["cases"], ["DrawRect/filled"])
            if capture:
                for mode in run_canvas_contracts.MODES:
                    self.assertTrue((root / "captures" / "test_fixture_canvas" / mode).is_dir())
            return status, run.call_args_list

    def test_uses_renderer_and_exactly_four_clean_mode_environments(self):
        status, calls = self.run_fixture("PASS: DrawRect/filled\nTEST_COMPLETE\n")
        self.assertEqual(status, 0)
        self.assertEqual(len(calls), 4)
        for call, (mode, settings) in zip(calls, run_canvas_contracts.MODES.items()):
            command = call.args[0]
            self.assertNotIn("--headless", command)
            self.assertNotIn("--user-data-dir", command)
            self.assertIn("gl_compatibility", command)
            self.assertEqual(call.kwargs["env"]["LIBGL_ALWAYS_SOFTWARE"], "1")
            self.assertEqual(Path(call.kwargs["env"]["XDG_DATA_HOME"]).name, mode)
            for key in ("VG_FORCE_AST", "VG_JIT"):
                self.assertEqual(call.kwargs["env"].get(key), settings.get(key))

    def test_rejects_missing_duplicate_error_and_nonzero_results(self):
        valid = "PASS: DrawRect/filled\nTEST_COMPLETE\n"
        for output, code in [
            ("TEST_COMPLETE\n", 0),
            (valid + "PASS: DrawRect/filled\n", 0),
            (valid + "ERROR: no framebuffer\n", 0),
            (valid, 1),
            ("FAIL: DrawRect/filled\nTEST_COMPLETE\n", 0),
        ]:
            with self.subTest(output=output, code=code):
                status, _ = self.run_fixture(output, code)
                self.assertEqual(status, 1)

    def test_timeout_cannot_receive_coverage_credit(self):
        status, calls = self.run_fixture("", timeout=True)
        self.assertEqual(status, 1)
        self.assertEqual(len(calls), 4)

    def test_captures_are_separate_for_each_mode(self):
        status, calls = self.run_fixture("PASS: DrawRect/filled\nTEST_COMPLETE\n", capture=True)
        self.assertEqual(status, 0)
        for call, mode in zip(calls, run_canvas_contracts.MODES):
            self.assertEqual(Path(call.args[0][-1]).name, mode)


if __name__ == "__main__":
    unittest.main()
