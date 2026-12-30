"""Offline scene selection, helper signatures and archive isolation."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile

TEST = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(TEST / "scenes"), str(TEST / "release")]
try:
    import actor_scope
    import bhunp
    import build_scenes
    import fast_travel
    import modes
    import movement
    import obody
    import photographs
    import scene_catalog as catalog
    import smi
    import vr_gameplay
finally:
    del sys.path[:2]


def plans():
    for menu in (False, True):
        for mode, scene in enumerate(("Observation", "Calendar", "Observation")):
            yield scene, modes.scenario(mode, via_menu=menu)
        prompt = {"text": "dialogue", "choices": ["yes", "no"]}
        yield "Survival", modes.scenario(2, prompt, via_menu=menu)
    yield "SurvivalImproved", smi.scenario()
    for name in ("journey", "rates", "menu"):
        yield "Observation", fast_travel.scenario(name)
    for menu in (None, "new", "reload", "travel"):
        yield "Observation", vr_gameplay.scenario(menu)
    yield "Observation", vr_gameplay.scenario(journey=True)
    for option in (False, True):
        yield "Observation", movement.scenario(new_game=option)
        yield "Observation", actor_scope.scenario(first_meal=option)
    yield "Observation", actor_scope.scenario("menu42")
    for kind in ("calibrate", "series", "food", "character"):
        fixture = None if kind == "character" else {}
        scene = "Calendar" if kind in ("series", "food") else "Observation"
        yield scene, photographs.scenario("p1", fixture, ["front"], kind)
    for family, outfits in obody.GARMENTS.items():
        shapes = {key: {"shapes": {name: {"indices": [0, 1]}}} for key, name in outfits.items()}
        for smoke in (False, True):
            yield "OBody", obody.Trial("case1", family, {family: shapes}, smoke).plan()
    profile = json.loads((TEST.parent / "main/resources/profiles/bhunp.json").read_bytes())
    expected = {row["name"]: 0.0 for row in profile["outputs"]}
    for diet in (False, True):
        yield "Calendar" if diet else "Observation", bhunp.scenario([21, 174, 327], expected, diet=diet)


class SceneSelection(unittest.TestCase):
    def test_plans_use_exact_helper_sets_and_declared_global_functions(self):
        helpers = {}
        for source in (TEST / "papyrus").glob("LP*.psc"):
            signatures = re.findall(r"(?im)\bfunction\s+(\w+)\(([^)]*)\)\s+global\b",
                                    source.read_text(encoding="utf-8"))
            helpers[source.stem] = {fn: len(params.split(",")) if params.strip() else 0
                                    for fn, params in signatures}
        seen = set()
        for expected, plan in plans():
            with self.subTest(name=plan["name"], scene=expected):
                self.assertEqual(catalog.for_scenario(plan), expected)
                seen.add(expected)
                for step in plan["steps"]:
                    args = step["args"]
                    if step["tool"] == "papyrus" and args.get("script") in helpers:
                        self.assertEqual(helpers[args["script"]][args["function"]], len(args["args"]))
        self.assertEqual(seen, set(catalog.SCENES) - {catalog.ACTORS})

    def test_no_silent_fallback_to_another_scene(self):
        for name in ("LivingPhysique", "LPUnknown", "LPActorIntegrationQuest"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                catalog.for_scenario({"steps": [{"tool": "papyrus", "args": {"action": "call", "script": name}}]})


def pex(name):
    def string(value):
        return len(value).to_bytes(2, "big") + value
    return (bytes.fromhex("fa57c0de 0302 0001") + b"12345678" + string(b"D:\\temp\\" + name + b".psc")
            + string(b"Builder") + string(b"Host") + b"\0\1" + string(name) + b"\0payload")


class ScenePackaging(unittest.TestCase):
    def test_strip_source_path_and_verify_deterministic_output(self):
        raw = pex(b"LPReleaseRead")
        data = build_scenes.normalize_pex(raw, "LPReleaseRead")
        self.assertNotIn(b"temp", data)
        self.assertNotIn(b"Builder", data)
        self.assertNotIn(b"Host", data)
        with self.assertRaises(ValueError):
            build_scenes.normalize_pex(raw, "LivingPhysique")
        with tempfile.TemporaryDirectory() as directory:
            outputs = []
            for label in ("a", "b"):
                folder = Path(directory) / label
                content = {"Scripts/LPReleaseRead.pex": data}
                report = build_scenes.write_scene(folder, "Observation", content)
                with ZipFile(folder / report["file"]) as archive:
                    self.assertEqual(archive.namelist(), list(content))
                    self.assertEqual(archive.read(archive.namelist()[0]), data)
                outputs.append(report)
            self.assertEqual(outputs[0], outputs[1])

    def test_deny_missing_replaced_and_extra_runtime_files(self):
        good = {"Scripts/LPReleaseRead.pex": build_scenes.normalize_pex(pex(b"LPReleaseRead"), "LPReleaseRead")}
        forbidden = ("SKSE/Plugins/LivingPhysique.dll", "SKSE/Plugins/LivingPhysique/settings.json",
                     "Scripts/LivingPhysique.pex", "Scripts/NiOverride.pex", "Scripts/Debug.pex",
                     "scripts/lpreleaseread.pex", "Scripts/LPReleaseClock.pex",
                     "test_CLAWLPRegression.esp", "meshes/body.tri", "configuration/profiles/himbo.json")
        with tempfile.TemporaryDirectory() as directory:
            for path in forbidden:
                with self.subTest(path=path), self.assertRaises(ValueError):
                    build_scenes.write_scene(Path(directory), "Observation", {**good, path: b"unexpected"})
            with self.assertRaises(ValueError):
                build_scenes.write_scene(Path(directory), "Calendar", good)
            with self.assertRaises(ValueError):
                build_scenes.write_scene(Path(directory), "Observation",
                                         {"Scripts/LPReleaseRead.pex": pex(b"NiOverride")})
            self.assertEqual(list(Path(directory).iterdir()), [])


@unittest.skipUnless(os.environ.get("LP_SCENE_NATIVE"), "Set LP_SCENE_NATIVE to the offline workbench CLI")
class SceneDiagnostics(unittest.TestCase):
    def test_reports_do_not_stage_eys_resources(self):
        cli = os.environ["LP_SCENE_NATIVE"]
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            template = root / "template.json"
            template.write_text(json.dumps({"schemaVersion": 1, "fixture": {
                "saveStem": "synthetic", "essSha256": "a" * 64, "skseSha256": "b" * 64}}))
            plans = root / "plans"
            oracle = root / "actor"
            for script, args in (
                ("prepare_live_acceptance.py", ["--template", template, "--native-cli", cli, "--output", plans]),
                ("actor-integration-oracle.py", ["--native", cli, "--output-dir", oracle]),
            ):
                subprocess.run([sys.executable, "-B", TEST / "python" / script, *args],
                               check=True, stdout=subprocess.PIPE, timeout=30)
            prep = json.loads((plans / "preparation.json").read_bytes())
            self.assertEqual(prep["scenePlugin"], "test_CLAWLPRegression.esp")
            modes = {"combat-capture": "off", "eligibility-and-displacement": "off",
                     "nutrition-cap-and-food": "standalone"}
            self.assertEqual({k: v["nutritionMode"] for k, v in prep["scenarios"].items()}, modes)
            self.assertFalse(prep["requiredActors"]["player"])
            pair = json.loads((oracle / "oracle.json").read_bytes())
            self.assertTrue(pair["requiredActors"]["player"])
            self.assertNotEqual(pair["trainedMorphs"], pair["controlMorphs"])
            self.assertTrue(all("config" not in req for req in pair["requests"]))
            expected = {"template.json", "actor/oracle.json", "plans/preparation.json", "plans/compiled-oracles.json"}
            expected.update(f"plans/{name}/scenario.json" for name in modes)
            self.assertEqual({p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()}, expected)


if __name__ == "__main__":
    unittest.main()
