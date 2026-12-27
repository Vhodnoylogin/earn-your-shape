"""Verify deterministic release archives and reject ambiguous member names."""
import os
from pathlib import Path
import sys
import tempfile
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
try:
    from release_zip import write_verified
finally:
    del sys.path[0]


class ReleaseArchive(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(dir=os.environ.get("LP_TEST_SCRATCH"))
        self.addCleanup(directory.cleanup)
        self.archive = Path(directory.name) / "release.zip"

    def test_fixed_order_time_and_content(self):
        data = {"SKSE/Plugins/settings.json": b"{}", "NOTICES.txt": b"notice"}
        write_verified(self.archive, data)
        previous = self.archive.read_bytes()
        with self.assertRaises(FileExistsError):
            write_verified(self.archive, {"other": b"other"})
        write_verified(self.archive, dict(reversed(data.items())), replace=True)
        self.assertEqual(self.archive.read_bytes(), previous)
        with ZipFile(self.archive) as archive:
            self.assertEqual(archive.namelist(), sorted(data))
            for entry in archive.infolist():
                self.assertEqual(entry.date_time, (1980, 1, 1, 0, 0, 0))
                self.assertEqual(archive.read(entry), data[entry.filename])

    def test_reject_unsafe_members_before_replace(self):
        self.archive.write_bytes(b"keep")
        for name in ("", "a/b", "../b", r"a\b", "/b", "a/.", "a /b", "a./b", "b\0a", "a//b", "A:b"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                write_verified(self.archive, {"A/B": b"1", name: b"2"}, replace=True)
            self.assertEqual(self.archive.read_bytes(), b"keep")
