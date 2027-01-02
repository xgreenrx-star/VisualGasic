import tempfile
import unittest
from pathlib import Path

from run_command_contracts import discover, inspect_output


class CommandContractTests(unittest.TestCase):
    def test_requires_exactly_one_result_per_case_and_completion(self):
        expected = {"Val/text-prefix", "Val/bad-text"}
        valid = "PASS: Val/text-prefix\nPASS: Val/bad-text\nTEST_COMPLETE\n"
        self.assertTrue(inspect_output(expected, valid, 0)["ok"])
        for output, code in [
            (valid.replace("PASS: Val/bad-text", "FAIL: Val/bad-text: got 42"), 0),
            (valid.replace("PASS: Val/bad-text\n", ""), 0),
            (valid + "PASS: Val/bad-text\n", 0),
            (valid + "PASS: Val/unexpected\n", 0),
            (valid.replace("TEST_COMPLETE\n", ""), 0),
            (valid + "[VG Runtime Error 13] Type mismatch\n", 0),
            (valid + "ERROR: Condition is true.\n", 0),
            (valid, 124),
        ]:
            with self.subTest(output=output, code=code):
                self.assertFalse(inspect_output(expected, output, code)["ok"])

    def test_discovery_rejects_unknown_and_duplicate_cases(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "contracts.vg"
            inventory = {"val": "Val"}
            path.write_text('Check("Val/zero", Val("") = 0)\n', encoding="utf-8")
            self.assertEqual(discover([path], inventory), {path: {"Val/zero"}})
            with self.assertRaisesRegex(ValueError, "unique"):
                discover([path, path], inventory)
            path.write_text('Check("Unknown/zero", False)\n', encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "unknown commands"):
                discover([path], inventory)

    def test_discovery_recognizes_callback_and_qb_names(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "contracts.vg"
            inventory = {"_ready": "_ready", "inkey$": "InKey$", "put (qb)": "PUT (QB)"}
            path.write_text(
                'Check("_ready/called", True)\n'
                'Check("InKey$/key", True)\n'
                'Check("PUT (QB)/pixel", True)\n',
                encoding="utf-8",
            )
            self.assertEqual(discover([path], inventory), {path: {"_ready/called", "InKey$/key", "PUT (QB)/pixel"}})


if __name__ == "__main__":
    unittest.main()
