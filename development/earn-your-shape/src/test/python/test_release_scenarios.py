"""Offline structure checks for the private SE scenarios. Never start a game here."""
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "release"))
try:
    import actor_scope
    import bhunp
    import modes
    import movement
    import photographs
    import regional_gameplay
    import smi
finally:
    del sys.path[0]


def returned(step):
    return next(item["equals"] for item in step["assert"] if item["path"] == "returned")


class ReleaseScenarios(unittest.TestCase):
    def test_regional_training_needs_a_measurable_change_in_each_key(self):
        def case(biceps, triceps, forearm):
            return dict(regions={"arms": {"condition": .113}},
                        morphs=dict(ArmsBiceps=biceps, ArmsBicepsBack=triceps, ArmsFore=forearm))

        archery = case(.007, .015, .028)
        shield = case(.003, .034, .024)
        with self.assertRaisesRegex(ValueError, "ArmsBiceps does not exceed"):
            regional_gameplay.se(archery, case(.000388, .0043, .003), .002)
        doc = regional_gameplay.se(archery, shield, .002)
        submitted = [s["args"]["args"][-2:] for s in doc["steps"]
                     if s["args"].get("function") in ("SubmitActivity", "SubmitActivityFor")]
        self.assertEqual(submitted, [["archery", regional_gameplay.ARCHERY],
                                     ["block", regional_gameplay.BLOCKS]])
        by_name = {s["name"]: s for s in doc["steps"]}
        for actor in ("player", "NPC"):
            for key in regional_gameplay.ARM_KEYS:
                self.assertEqual(by_name[f"trained {actor} {key}"]["assert"],
                                 by_name[f"loaded {actor} {key}"]["assert"])

    def test_smi_requests_toggle_and_observes_the_providers_own_hunger(self):
        doc = smi.scenario()
        self.assertTrue(doc["requireSaveCustody"])
        self.assertEqual(doc["cell"], "QASmoke")
        steps = doc["steps"]
        reference = modes.scenario(2, via_menu=True)["steps"]
        self.assertEqual(steps[:len(reference)], reference)
        named = {s["name"]: s for s in steps}
        self.assertEqual(len(named), len(steps))
        commands = [s["args"]["command"] for s in steps if s["tool"] == "console"]
        self.assertEqual(commands, [
            "set Survival_HelpShown_Hunger to 1",
            "set Survival_HelpShown_Exhaustion to 1",
            "set Survival_HelpShown_Cold to 1",
            "set Survival_ModeToggle to 1",
            "set Survival_ModeToggle to 0",
        ])
        self.assertIn({"path": "returned", "min": 0x100}, named["SMI plugin present"]["assert"])
        self.assertEqual(sum(s["args"].get("function") == "EquipItem" for s in steps), 6)
        self.assertFalse(any(s.get("poll") and s["args"].get("function") in
                             {"EquipItem", "AdvanceTo", "AddItem", "SubmitActivity"} for s in steps))
        self.assertEqual(returned(named["Survival enabled by SMI"]), 1.)
        self.assertEqual(returned(named["Delegated after load"]), True)
        self.assertEqual(returned(named["Survival disabled by SMI"]), 0.)
        for i in range(2, 7):
            self.assertEqual(named[f"Hunger after apple {i}"]["args"]["function"], "Hunger")
            self.assertEqual(named[f"Reserve after apple {i}"]["args"]["function"], "Reserve")

    def test_bhunp_uses_real_npc_geometry_and_separate_meals(self):
        root = Path(__file__).resolve().parents[2] / "main/resources"
        profile = json.loads((root / "profiles/bhunp.json").read_bytes())
        expected = {row["name"]: 0. for row in profile["outputs"]}
        indices = [21, 174, 327]
        for diet in (False, True):
            doc = bhunp.scenario(indices, expected, diet=diet)
            self.assertTrue(doc["requireSaveCustody"])
            self.assertEqual(doc["cell"], "QASmoke")
            steps = doc["steps"]
            by_name = {step["name"]: step for step in steps}
            self.assertEqual(len(by_name), len(steps))
            samples = [x["args"]["request"] for x in steps if x["name"].startswith("Vertices ")]
            self.assertEqual(samples, [dict(targetFormId=int(bhunp.NPC, 16),
                                            selection=dict(name="BaseShape", indices=indices, topology=True))] * 4)
            for stage in (("fed", "low") if diet else ("trained",)):
                for key in expected:
                    args = by_name[stage + " " + key]["args"]
                    self.assertEqual(args["function"], "GetBodyMorph")
                    self.assertEqual(args["args"], [bhunp.ACTOR, key, "LivingPhysique.Morphs"])
            meals = [s for s in steps if s["args"].get("function") == "EquipItem"]
            self.assertEqual(len(meals), 6 if diet else 0)
            self.assertTrue(all(s["args"]["self"] == bhunp.ACTOR and not s.get("poll") for s in meals))
            self.assertEqual("NPC 600 seconds swim input" in by_name, not diet)
            if diet:
                self.assertTrue(by_name["NPC caught up"]["poll"])
                self.assertEqual(by_name["NPC caught up"]["args"]["function"], "Reserve")
                for index in range(1, 7):
                    step = by_name[f"Meal {index} credited"]
                    self.assertTrue(step["poll"])
                    self.assertEqual(step["args"]["function"], "Reserve")
                self.assertFalse(any(x.get("poll") for x in steps if x["args"].get("function") == "AdvanceTo"))

    def test_actual_movement_uses_no_training_api(self):
        doc = movement.scenario()
        self.assertNotIn("startMode", doc)
        self.assertEqual([s["name"] for s in doc["steps"][1:4]], ["save_game begin", "load_game begin", "Tracked"])
        fresh = movement.scenario(new_game=True)
        self.assertEqual(fresh["startMode"], "new-game")
        self.assertNotIn("cell", fresh)
        self.assertNotIn("fixture", fresh)
        self.assertFalse(any(s["tool"] in ("platform", "console") or s["args"].get("action") == "accept"
                             for s in fresh["steps"]))
        self.assertEqual(fresh["steps"][-1]["args"]["function"], "IsReady")
        self.assertNotIn("fixture", doc)
        steps = doc["steps"]
        self.assertNotIn("SubmitActivity", [s["args"].get("function") for s in steps])
        controls = [s for s in steps if s["args"].get("request", {}).get("action") == "move"]
        self.assertEqual(len(controls), 4)
        for step in controls:
            self.assertFalse(step.get("poll"))
            self.assertEqual(step["args"]["operation"], "input.perform")
            self.assertEqual(step["args"]["request"], dict(domain="se-gameplay", action="move",
                                                          direction="forward", durationSeconds=.8))
            self.assertIn(dict(path="inputReceipt.up.released", equals=True), step["assert"])

    def test_installed_mode_before_requests(self):
        for mode in range(3):
            doc = modes.scenario(mode)
            self.assertTrue(doc["requireSaveCustody"])
            self.assertEqual(doc["cell"], "QASmoke")
            steps = doc["steps"]
            self.assertEqual(returned(steps[5]), mode)
            self.assertEqual(steps[5]["args"]["function"], "GetNutritionMode")
            self.assertFalse(any(s["args"].get("function") == "SetNutritionMode" for s in steps[:6]))
            self.assertFalse(any(s["args"].get("action") == "accept" for s in steps))

    def test_official_prompt_is_exact(self):
        prompt = {"text": "test\r\ndialogue", "choices": ["yes", "no"]}
        steps = modes.scenario(2, prompt)["steps"]
        accept = [i for i, s in enumerate(steps) if s["args"].get("action") == "accept"]
        self.assertEqual(len(accept), 1)
        i = accept[0]
        self.assertEqual(steps[i]["args"], {"action": "accept", "index": 0})
        self.assertEqual(steps[i + 1]["assert"], [{"path": "messageBoxOpen", "equals": False}])
        self.assertEqual(steps[i - 3]["args"]["action"], "list")
        self.assertTrue(steps[i - 3]["poll"])
        for read in steps[i - 2:i]:
            self.assertEqual(read["args"]["action"], "describe")
            self.assertEqual({a["path"]: a["equals"] for a in read["assert"]}, {
                "messageBoxOpen": True, "bodyText": "test \ndialogue", "buttons": prompt["choices"],
                "cancelIndex": -1})
        for invalid in ({"text": "", "choices": ["yes", "no"]}, {"text": "t", "choices": ["a", "a"]}):
            with self.assertRaises(ValueError):
                modes.scenario(2, invalid)
        with self.assertRaises(ValueError):
            modes.scenario(1, prompt)

    def test_official_hunger_and_cost_use_distinct_units(self):
        prompt = {"text": "dialogue", "choices": ["yes", "no"]}
        steps = modes.scenario(2, prompt)["steps"]
        settings = json.loads((Path(__file__).resolve().parents[2] / "main/resources/settings.json").read_bytes())
        by_name = {s["name"]: s for s in steps}

        def bounds(name):
            limits = {k: v for s in by_name[name]["assert"] if s["path"] == "returned"
                      for k, v in s.items() if k in ("min", "max")}
            return limits["min"], limits["max"]

        seconds = by_name["Submit swim under Survival"]["args"]["args"][1]
        nutrition = settings["nutrition"]
        capacity = nutrition["basalPerDay"] * nutrition["reserveDays"]
        expected = -seconds * settings["activities"]["swim"]["energyPerUnit"] / capacity
        low, high = bounds("Activity draws reserve")
        self.assertLessEqual(low, expected)
        self.assertLessEqual(expected, high)
        self.assertLess(high, 0.)
        self.assertLess(high - low, .001)
        self.assertGreater(bounds("Hunger before apple")[0], bounds("Hunger after apple")[1])
        self.assertGreater(bounds("Hunger after apple 4")[0], 80)
        self.assertLess(bounds("Hunger after apple 5")[1], 80)
        self.assertGreater(bounds("Surplus only once fed")[0], 0.)
        self.assertEqual([returned(by_name[f"Stock after {i}"]) for i in range(1, 7)], [5, 4, 3, 2, 1, 0])

    def test_meals_and_survival_from_the_same_mcm_installation(self):
        for mode in (1, 2):
            steps = modes.scenario(mode, via_menu=True)["steps"]
            self.assertEqual(returned(steps[5]), 0)
            self.assertEqual([returned(q) for q in steps if q["name"] == "After choice native mode"], [mode])
            names = [q["name"] for q in steps]
            self.assertLess(names.index("After choice rendered label"), names.index("Stock test food"))
            self.assertFalse(any(q["args"].get("function") == "SetNutritionMode" for q in steps))

    def test_actor_scope_mcm_and_disposable_follower(self):
        scenario = actor_scope.scenario()
        self.assertTrue(scenario["requireSaveCustody"])
        self.assertEqual(scenario["cell"], "QASmoke")
        self.assertNotIn("fixture", scenario)
        steps = scenario["steps"]
        self.assertEqual([returned(q) for q in steps if q["name"] == "After scope native scope"], [0, 1, 2, 1, 2])
        self.assertEqual([returned(q) for q in steps if q["name"] == "After choice native mode"], [0, 1, 2, 1])
        self.assertEqual([returned(q) for q in steps if q["name"] == "Open menu native scope"], [0, 1])
        self.assertEqual([returned(q) for q in steps if q["name"] == "Open menu native mode"], [0, 1])
        self.assertEqual(sum(q["name"] == "Three displayed scopes" for q in steps), 5)
        for step in steps:
            if step.get("poll") and step["tool"] == "papyrus":
                self.assertEqual(step["args"]["script"], "LPReleaseRead")
                self.assertIn(step["args"]["function"], {"Tracked", "Source", "Forearm", "ArmCondition"})
        self.assertEqual([q["args"]["self"]["form"] for q in steps if q["args"].get("function") == "MoveTo"],
                         ["0x0001348C"])
        self.assertEqual([q["args"]["args"][0] for q in steps if q["args"].get("function") == "SetPlayerTeammate"],
                         [True, False])
        self.assertFalse(any(q.get("poll") for q in steps if q["args"].get("function", "").startswith(("Set", "Reset", "Submit"))))

    def test_mcm_photos_open_the_visible_journal_panel_and_cover_each_choice(self):
        prefix = "Wait for LP-photo-menu42-"
        steps = actor_scope.scenario("menu42")["steps"]
        opens = [s["args"]["path"] for s in steps if s["name"] == "Open MCM"]
        self.assertEqual(opens, ["_root.QuestJournalFader.Menu_mc.ConfigPanelOpen"] * 2)
        shots = [(i, s["name"][len(prefix):]) for i, s in enumerate(steps) if s["name"].startswith(prefix)]
        self.assertEqual([label for _, label in shots], [
            "general", "mode-1", "mode-2", "mode-3", "general-survival",
            "scope-1", "scope-2", "scope-3", "general-all", "general-applied",
        ])
        self.assertEqual(steps[shots[0][0] - 1]["name"], "Options visible")
        for i, label in shots:
            if label.startswith(("mode-", "scope-")):
                checked = steps[i - 1]
                self.assertTrue(checked["args"]["path"].endswith("dialog.menuList.selectedIndex"))
                self.assertIn({"path": "value", "equals": int(label[-1]) - 1}, checked["assert"])
                self.assertTrue(steps[i + 1]["name"].startswith("Accept "))
        self.assertFalse(any("LP-photo-" in s["name"] for s in actor_scope.scenario()["steps"]))

    def test_skyui_mode_and_save(self):
        steps = modes.scenario(0)["steps"]
        reads = [returned(q) for q in steps if q["name"] == "After choice native mode"]
        self.assertEqual(reads, [0, 1, 2, 1, 0])
        self.assertEqual([returned(q) for q in steps if q["name"] == "Open menu native mode"], [0, 1])
        self.assertEqual(sum(q["name"] == "Three displayed choices" for q in steps), 5)
        self.assertFalse(any(s["tool"] == "gfx" for s in modes.scenario(1)["steps"]))
        self.assertFalse(any(s["tool"] == "gfx" for s in modes.scenario(2)["steps"]))

    def test_comparison_custody_and_camera(self):
        for kind, counts in (("calibrate", (1, 0, 0)), ("series", (3, 30, 0)), ("food", (2, 30, 42))):
            with self.subTest(kind=kind):
                steps = photographs.scenario("p1", {}, ["front", "angle"], kind)["steps"]
                markers = [i for i, s in enumerate(steps) if "LP-photo-" in s["name"]]
                self.assertEqual(len(markers), counts[0] * 2)
                for i in markers:
                    for adjacent in (steps[i - 1], steps[i + 1]):
                        self.assertEqual(adjacent["tool"], "camera")
                        self.assertEqual(adjacent["args"]["action"], "get")
                        self.assertEqual({r["path"]: r["equals"] for r in adjacent["assert"]},
                                         {"freeCam": True, "freeCamOwned": True, "showMenus": False})
                for fn, n in zip(("SubmitActivity", "EquipItem"), counts[1:]):
                    actions = [s for s in steps if s["args"].get("function") == fn]
                    self.assertEqual(len(actions), n)
                    self.assertFalse(any(s.get("poll") for s in actions))
                self.assertFalse(any(s["tool"] == "capture" for s in steps))
                self.assertFalse(any(s.get("poll") and s["args"].get("script") != "LPReleaseRead"
                                     for s in steps))
                self.assertEqual(sum(s["args"].get("command") == "tm" for s in steps), counts[0] * 2)

    def test_initialize_skin_tone_before_save(self):
        starter = photographs.scenario("p3", None, ["front", "angle"], "character")
        self.assertEqual(starter["startMode"], "new-game")
        self.assertNotIn("fixture", starter)
        steps = starter["steps"]
        self.assertEqual([returned(q) for q in steps if q["args"].get("function") == "GetNumTintsByType"], [1, 1])
        self.assertEqual([q["args"]["request"]["action"] for q in steps if q["tool"] == "platform"],
                         ["save_game", "load_game"])
        self.assertFalse(any(q["args"].get("function") == "SubmitActivity" for q in steps))
        with self.assertRaises(ValueError):
            photographs.scenario("p1", {}, ["front"], "character")
        with self.assertRaises(ValueError):
            photographs.scenario("p2", None, ["front"], "series")

    def test_reject_ambiguous_inputs(self):
        for views in ([], ["missing"], ["front", "front"]):
            with self.assertRaises(ValueError):
                photographs.scenario("p1", {}, views)
        for name in ("", "../p", "x/y"):
            with self.assertRaises(ValueError):
                photographs.scenario(name, {}, ["front"])
        with self.assertRaises(ValueError):
            photographs.scenario("p1", {}, ["front"], "unknown")
