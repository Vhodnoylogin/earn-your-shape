"""Offline negative checks for the game comparison export."""
from copy import deepcopy
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "release"))
try:
    from select_frames import collect
    from capture import sessions
finally:
    del sys.path[0]


def store(p, doc):
    p.write_text(json.dumps(doc), encoding="ascii")


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


class ExportTests(unittest.TestCase):
    def setUp(self):
        d = TemporaryDirectory(dir=os.environ.get("LP_TEST_SCRATCH"))
        self.addCleanup(d.cleanup)
        self.root = Path(d.name).resolve()
        self.trial = self.root / "p1"
        self.run = self.root / "runtime/runs/test"
        self.run.mkdir(parents=True)
        (self.trial / "shots").mkdir(parents=True)
        self.receipt = dict(run=str(self.run), result="passed", restored=True, launchNoticeClosed=True)
        store(self.trial / "managed.json", self.receipt)
        store(self.trial / "config.json", {"runtime": str(self.root / "runtime")})
        store(self.run / "state.json", {"done": True})
        before = self.run / "original-saves-before.json"
        store(before, {"snapshot": []})
        store(self.run / "original-saves-final.json", dict(snapshot=[], before={"sha256": sha(before)},
              difference={"identical": True}, status="unchanged"))
        self.steps = []
        self.checks = [dict(name="Executor readiness", result="passed")]

        def push(name, **data):
            self.steps.append({"name": name})
            self.checks.append(dict(name=name, result="passed", observation=data))

        for name, value in (("Initial weight", 75), ("Final weight", 75), ("Initial skin tone", -1),
                            ("Final skin tone", -1), ("Initial belly", 0.), ("Surplus belly", .9)):
            push(name, returned=value)
        self.frames = []
        for name in ("balanced-front", "surplus-front"):
            pose = dict(freeCam=True, freeCamOwned=True, showMenus=False,
                        camX=-100., camY=4., camZ=7., camPitch=0., camYaw=.75, worldFov=80.)
            push("Before " + name, **pose)
            file = self.trial / "shots" / (name + ".png")
            # Only signature and dimensions matter to the exporter. Browser decoding
            # and visual inspection are separate checks on genuine captures.
            file.write_bytes(b"\x89PNG\r\n\x1a\n" + bytes(8) + struct.pack(">II", 1504, 1880) + name.encode())
            self.frames.append(dict(name=name, index=len(self.steps), run=self.run.name, sha256=sha(file)))
            push("Wait for LP-photo-p1-" + name)
            push("After " + name, **pose)
        self.update_frames()
        store(self.trial / "scenario.json", dict(requireSaveCustody=True, cell="QASmoke", steps=self.steps,
              fixture=dict(essSha256="a" * 64, skseSha256="b" * 64)))
        self.update_checks(self.checks)

    def update_frames(self):
        (self.trial / "frames.jsonl").write_text("\n".join(map(json.dumps, self.frames)), encoding="ascii")

    def update_checks(self, checks):
        store(self.run / "result.json", dict(result="passed", restored=True, restoreErrors=[], checks=checks))

    def export(self):
        return collect(self.trial, "food", ["front"])

    def test_only_measurements_and_shots(self):
        record, images = self.export()
        self.assertEqual(set(record), {"weight", "seed", "poses", "metrics", "images"})
        self.assertEqual(record["metrics"], {"balanced": 0., "surplus": .9})
        self.assertEqual(set(images), {"balanced-front", "surplus-front"})
        self.assertNotIn(str(self.root), json.dumps(record))

    def test_wait_for_new_managed_runtime(self):
        runs = self.root / "new-runtime" / "runs"
        self.assertEqual(sessions(runs), set())
        self.assertFalse(runs.exists())
        (runs / "first").mkdir(parents=True)
        self.assertEqual(sessions(runs), {runs / "first"})

    def test_camera_and_actor_changes(self):
        for name, key, value in (("After surplus-front", "worldFov", 79.), ("Before balanced-front", "camX", 0.),
                                 ("Before surplus-front", "showMenus", True), ("After balanced-front", "freeCamOwned", False),
                                 ("Final weight", "returned", 74), ("Final skin tone", "returned", 0)):
            checks = deepcopy(self.checks)
            next(c for c in checks if c["name"] == name)["observation"][key] = value
            self.update_checks(checks)
            with self.subTest(key=key, name=name), self.assertRaises(ValueError):
                self.export()

    def test_wrong_trial_or_modified_image(self):
        self.frames[0]["run"] = "another"
        self.update_frames()
        with self.assertRaises(ValueError):
            self.export()
        self.frames[0]["run"] = self.run.name
        self.update_frames()
        with (self.trial / "shots/balanced-front.png").open("ab") as stream:
            stream.write(b"changed")
        with self.assertRaises(ValueError):
            self.export()

    def test_restore_queue_and_saves(self):
        for key in ("restored", "launchNoticeClosed"):
            store(self.trial / "managed.json", {**self.receipt, key: False})
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.export()
        store(self.trial / "managed.json", self.receipt)
        store(self.run / "original-saves-before.json", {"snapshot": ["changed"]})
        with self.assertRaises(ValueError):
            self.export()
