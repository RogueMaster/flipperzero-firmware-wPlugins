# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris

"""What an update of the models tells, and the models that it refuses."""

import importlib.util
import unittest
from pathlib import Path

PATH = Path(__file__).resolve().parents[1] / "scripts" / "update-models.py"
spec = importlib.util.spec_from_file_location("update_models", PATH)
update_models = importlib.util.module_from_spec(spec)
spec.loader.exec_module(update_models)


class Describe(unittest.TestCase):
    def test_a_lower_score_comes_with_a_warning(self):
        text = update_models.describe([("GPIO", 0.9, 0.921), ("U2F", 0.87, 0.785)])
        self.assertTrue(
            text.startswith("> [!WARNING]\n> Lower scores than before: U2F.\n\n")
        )
        self.assertIn("| GPIO | 90.0% | 92.1% | +2.1 |", text)
        self.assertIn("| U2F | 87.0% | 78.5% | -8.5 |", text)

    def test_other_changes_have_no_warning(self):
        text = update_models.describe(
            [("NFC", 0.9, 0.90001), ("New", None, 0.5), ("Old", 0.5, None)]
        )
        self.assertNotIn("WARNING", text)
        self.assertIn("| NFC | 90.0% | 90.0% | 0 |", text)
        self.assertIn("| New | unknown | 50.0% | unknown |", text)
        self.assertIn("| Old | 50.0% | unknown | unknown |", text)


class Check(unittest.TestCase):
    def test_a_model_is_accepted(self):
        update_models.check("WiFi Board", b"TLM1" + bytes(100))

    def test_anything_else_is_refused(self):
        large = b"TLM1" + bytes(update_models.LARGEST)
        for name, content in (
            ("../GPIO", b"TLM1"),
            ("GPIO", b"<html>"),
            ("GPIO", large),
        ):
            with self.subTest(name=name, size=len(content)), self.assertRaises(
                SystemExit
            ):
                update_models.check(name, content)


if __name__ == "__main__":
    unittest.main()
