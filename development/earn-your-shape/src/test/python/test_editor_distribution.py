"""The optional editor owns its own sources, caches and local settings."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
import package as runtime_package
sys.path.pop(0)


class GameArchiveInputs(unittest.TestCase):
    def test_editor_files_are_not_runtime_inputs(self):
        with (tempfile.TemporaryDirectory() as scratch,
              patch.object(runtime_package, "ROOT", Path(scratch)),
              patch.object(runtime_package, "MODULE", Path(scratch) / "development/earn-your-shape")):
            root = Path(scratch)
            (root / "development/earn-your-shape/src/main/fitness").mkdir(parents=True)
            (root / "development/earn-your-shape/src/main/fitness/Training.cpp").write_bytes(b"native")
            (root / "LICENSE").write_bytes(b"License text")
            suite = root / "development/earn-your-shape/src/test/cpp/Tests.cmake"
            suite.parent.mkdir(parents=True)
            suite.write_bytes(b"# Test source list")
            before = runtime_package.source_hashes()
            self.assertIn("LICENSE", before)
            self.assertIn(suite.relative_to(root).as_posix(), before)
            self.assertIn("development/earn-your-shape/src/main/fitness/Training.cpp", before)
            editor = root / "development/morphbench-plugin"
            for name in ("build.local.json", "target/plugin/source.json", "src/main/web/addon.json"):
                path = editor / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"{}")
            (root / "development/another-module").mkdir()
            (root / "development/another-module/local.json").write_bytes(b"{}")
            self.assertEqual(before, runtime_package.source_hashes())


if __name__ == "__main__":
    unittest.main()
