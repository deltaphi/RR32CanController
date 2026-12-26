import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


sys.dont_write_bytecode = True
SCRIPT = Path(__file__).resolve().parents[1] / "classmaker.py"
spec = importlib.util.spec_from_file_location("classmaker", SCRIPT)
classmaker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(classmaker)


class ClassmakerTest(unittest.TestCase):
    def test_names(self):
        for stem, expected in (
            ("turnout_map", "TurnoutMap"),
            ("canManager", "CanManager"),
            ("CANManager", "CANManager"),
            ("new-model", "NewModel"),
        ):
            self.assertEqual(classmaker.makeClassName(stem), expected)
        for stem in ("123model", "bad.name", "---", "bad!name"):
            with self.assertRaises(ValueError):
                classmaker.makeClassName(stem)

    def test_generation_preserves_paths_and_existing_files(self):
        with tempfile.TemporaryDirectory() as root:
            command = [sys.executable, str(SCRIPT), "--root", root,
                       "--filename", "application/model/can_manager.h"]
            subprocess.run(command, check=True, capture_output=True)
            header = Path(root) / "application/model/can_manager.h"
            source = header.with_suffix(".cpp")
            self.assertIn("class CanManager", header.read_text())
            self.assertIn("namespace application", header.read_text())
            self.assertIn('#include "application/model/can_manager.h"', source.read_text())
            header.write_text("existing user content")
            subprocess.run(command, check=True, capture_output=True)
            self.assertEqual(header.read_text(), "existing user content")

    def test_rejects_escape_from_root(self):
        with tempfile.TemporaryDirectory() as root:
            result = subprocess.run(
                [sys.executable, str(SCRIPT), "--root", root,
                 "--filename", "../escape.h"], capture_output=True)
            self.assertNotEqual(result.returncode, 0)

    def test_hyphenated_filename_generates_compilable_cpp(self):
        with tempfile.TemporaryDirectory() as root:
            subprocess.run(
                [sys.executable, str(SCRIPT), "--root", root,
                 "--filename", "new-model.h"], check=True, capture_output=True)
            subprocess.run(
                ["c++", "-fsyntax-only", str(Path(root) / "new-model.cpp")],
                check=True, capture_output=True)


if __name__ == "__main__":
    unittest.main()
