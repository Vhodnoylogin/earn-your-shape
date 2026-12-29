"""Validate the shared, read-only CLAW checkout contract, including release pins."""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location(
    "lp_projection_dependency", ROOT / "src/main/python/projection.py")
assert SPEC is not None and SPEC.loader is not None
projection = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(projection)


class ProjectionDependencyTests(unittest.TestCase):
    def setUp(self) -> None:
        scratch = Path(os.environ.get("LP_TEST_SCRATCH", ROOT.parents[1] / "target"))
        scratch.mkdir(parents=True, exist_ok=True)
        temporary = tempfile.TemporaryDirectory(prefix="projection with spaces ", dir=scratch)
        self.addCleanup(temporary.cleanup)
        folder = Path(temporary.name)
        self.product = folder / "earn-your-shape"
        self.product.mkdir()
        self.claw = folder / "claw/development/common part"
        self.manifest = self.product / "projection-source.json"
        self.identity = projection.load_manifest()
        for name in self.identity["files"]:
            path = self.claw / name
            path.parent.mkdir(parents=True, exist_ok=True)
            data = ("fixture " + name).encode()
            path.write_bytes(data)
            self.identity["files"][name] = hashlib.sha256(data).hexdigest()
        self.write_manifest()

    def write_manifest(self) -> None:
        self.manifest.write_text(json.dumps(self.identity), encoding="utf-8")

    def resolve(self, **options):
        return projection.resolve(product=self.product, manifest=self.manifest, **options)

    @mock.patch.dict(os.environ, {"CLAW_COMMON": ""})
    def test_reads_sibling_in_place_without_vendoring(self):
        before = set(self.product.parent.rglob("*"))
        path, actual = self.resolve(release=True)
        self.assertEqual(path, self.claw)
        self.assertEqual(actual, self.identity)
        self.assertEqual(set(self.product.parent.rglob("*")), before)

    def test_precedence_missing_input_and_no_cache_fallback(self):
        with mock.patch.dict(os.environ, {"CLAW_COMMON": str(self.claw.parent)}):
            with self.assertRaisesRegex(ValueError, "CLAW_COMMON"):
                self.resolve()
            self.assertEqual(self.resolve(source=self.claw)[0], self.claw)
        with mock.patch.dict(os.environ, {"CLAW_COMMON": str(self.claw)}):
            self.assertEqual(self.resolve()[0], self.claw)
            with self.assertRaisesRegex(ValueError, "Missing"):
                self.resolve(source=self.product)

    def test_local_arithmetic_experiment_has_real_digest_and_cannot_ship(self):
        name = projection.IMPLEMENTATION
        data = b"// implementation-only edit\n"
        (self.claw / name).write_bytes(data)
        _, actual = self.resolve(source=self.claw)
        self.assertFalse(actual["reviewed"])
        self.assertIsNone(actual["revision"])
        self.assertEqual(actual["files"][name], hashlib.sha256(data).hexdigest())
        with self.assertRaisesRegex(ValueError, "Projection.inl"):
            self.resolve(source=self.claw, release=True)

    def test_changed_header_or_build_recipe_is_always_rejected(self):
        for name in (projection.HEADER, projection.RECIPE):
            path = self.claw / name
            original = path.read_bytes()
            path.write_bytes(original + b"\n")
            for release in (False, True):
                with self.subTest(name=name, release=release), self.assertRaisesRegex(ValueError, "Unreviewed"):
                    self.resolve(source=self.claw, release=release)
            path.write_bytes(original)

    def test_invalid_manifests_fail_before_resolution(self):
        for field, value in (("schema", 1), ("repository", "another repository"),
                             ("revision", "main"), ("directory", "../other"),
                             ("files", {"../../extra": "0" * 64}),
                             ("files", {**self.identity["files"], projection.RECIPE: ""})):
            self.manifest.write_text(json.dumps({**self.identity, field: value}), encoding="utf-8")
            with self.subTest(field=field), self.assertRaises(ValueError):
                self.resolve(source=self.claw)


if __name__ == "__main__":
    unittest.main()
