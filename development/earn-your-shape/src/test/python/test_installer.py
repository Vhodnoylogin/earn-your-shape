"""Check the single player installer. The Bridge test uses its offline planner only."""
from __future__ import annotations

import itertools
import json
import os
from pathlib import Path, PurePosixPath
import sys
import unittest
import xml.etree.ElementTree as ET
from zipfile import ZipFile

DEV = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(DEV / "tools"))
import installer

RESOURCES = DEV / "src/main/resources"
MODULE = RESOURCES / "fomod/ModuleConfig.xml"
MODES = ("off", "standalone", "survival")
MENU = {"Scripts/LivingPhysiqueMCM.pex", "LivingPhysiqueMCM.esp"}
API = "Scripts/LivingPhysique.pex"
DLL = "SKSE/Plugins/LivingPhysique.dll"
SETTINGS = "SKSE/Plugins/LivingPhysique/settings.json"


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self.common = {DLL: b"dll", API: b"api"}
        self.files = {**self.common, SETTINGS: (RESOURCES / "settings.json").read_bytes(),
                      **{name: name.encode() for name in MENU}}

    def test_exclusive_mode_and_independent_menu(self):
        package = installer.assemble(self.files, "2.3.4", MODULE)
        info = ET.fromstring(package["fomod/info.xml"])
        self.assertEqual(info.findtext("Version"), "2.3.4")
        self.assertEqual(info.findtext("Name"), "Earn Your Shape")
        self.assertEqual(info.findtext("Id"), "198750")
        xml = ET.fromstring(package["fomod/ModuleConfig.xml"])
        self.assertEqual(xml.findtext("moduleName"), info.findtext("Name"))
        self.assertEqual(xml.find("requiredInstallFiles/folder").attrib,
                         {"source": "00 Runtime", "destination": ""})
        groups = xml.findall(".//group")
        self.assertEqual([g.get("type") for g in groups], ["SelectExactlyOne"] * 2)
        modes, menus = [g.findall("plugins/plugin") for g in groups]
        self.assertEqual((len(modes), len(menus)), (3, 2))
        for group, default in ((modes, 0), (menus, 1)):
            self.assertEqual([item.find("typeDescriptor/type").get("name") for item in group],
                             ["Recommended" if i == default else "Optional" for i in range(len(group))])
        self.assertEqual({name for name in package if name.startswith("00 Runtime/")},
                         {"00 Runtime/" + name for name in self.common})
        self.assertEqual({name for name in package if name.startswith("20 SkyUI/")},
                         {"20 SkyUI/" + name for name in MENU})
        self.assertIsNone(menus[0].find("files"))
        self.assertEqual(menus[1].find("files/folder").get("source"), "20 SkyUI")
        for mode, element in zip(MODES, modes, strict=True):
            source = element.find("files/folder").get("source").replace(chr(92), "/")
            expected = json.loads(self.files[SETTINGS])
            expected["nutrition"]["mode"] = mode
            self.assertEqual(json.loads(package[f"{source}/{SETTINGS}"]), expected)

    def test_nexus_copy_uses_real_skyui_labels_and_game_dependencies(self):
        root = RESOURCES / "publication/nexus/draft"
        script = (RESOURCES.parent / "papyrus/LivingPhysiqueMCM.psc").read_text(encoding="utf-8")
        for lang in (root, root / "ru"):
            description = (lang / "description.bbcode.txt").read_text(encoding="utf-8")
            for key in ("_choices", "_scopeChoices"):
                for i in range(3):
                    line, = (s for s in script.splitlines() if f"{key}[{i}] =" in s)
                    self.assertIn("[b]" + line.split('"')[1] + "[/b]", description)
            for mod in (13434, 50371, 12604, 32444, 19080, 201, 46311, 198, 30174):
                self.assertIn(f"/mods/{mod}]", description)
            self.assertNotIn("Living Physique", description)
            self.assertNotIn("-source.zip", description)
            footer = description.rstrip().splitlines()
            self.assertTrue(footer[-2].startswith("[url=https://github.com/Vhodnoylogin/earn-your-shape]"))
            self.assertRegex(footer[-1], r"^\[img\]https://staticdelivery\.nexusmods\.com/[^\[]+\[/img\]$")
            self.assertLessEqual(len((lang / "summary.txt").read_text(encoding="utf-8").strip()), 350)

    def test_require_complete_inputs(self):
        for item in self.files:
            with self.subTest(missing=item), self.assertRaises(ValueError):
                installer.assemble({k: v for k, v in self.files.items() if k != item}, "1", MODULE)
        with self.assertRaises(ValueError):
            installer.mode_settings(self.files[SETTINGS], "auto")

    @unittest.skipUnless(os.getenv("LP_INSTALLER_ZIP") and os.getenv("LP_BRIDGE_SOURCE"),
                         "set LP_INSTALLER_ZIP and LP_BRIDGE_SOURCE to check the built ZIP with MO2 API Bridge")
    def test_real_archive_and_bridge(self):
        sys.path.insert(0, str(Path(os.environ["LP_BRIDGE_SOURCE"]).resolve(strict=True)))
        from plugin_mo2aibridge import fomod

        with ZipFile(os.environ["LP_INSTALLER_ZIP"]) as z:
            self.assertIsNone(z.testzip())
            info = ET.fromstring(z.read("fomod/info.xml"))
            self.assertEqual(info.findtext("Name"), "Earn Your Shape")
            self.assertEqual(ET.fromstring(z.read("fomod/ModuleConfig.xml")).findtext("moduleName"),
                             info.findtext("Name"))
            self.assertIn(b"Earn Your Shape", z.read("20 SkyUI/Scripts/LivingPhysiqueMCM.pex"))
            members = {name.lower(): name for name in z.namelist()}
            self.assertEqual(len(members), len(z.namelist()))
            for name in members:
                path = PurePosixPath(name)
                self.assertFalse(path.is_absolute() or ".." in path.parts or chr(92) in name)
                self.assertNotIn(path.suffix, {".tri", ".nif", ".dds", ".bsa", ".exe", ".zip", ".7z", ".pdb", ".psc", ".cpp", ".hpp", ".py"})
            root = fomod.parse(z.read("fomod/ModuleConfig.xml"))
            expected_common = {name.removeprefix("00 Runtime/") for name in z.namelist()
                               if name.startswith("00 Runtime/")}
            self.assertTrue({DLL, API}.issubset(expected_common))
            self.assertEqual({p for p in expected_common if p.lower().endswith((".pex", ".dll", ".esp"))},
                             {DLL, API})
            self.assertNotIn(SETTINGS, expected_common)
            self.assertEqual(len([p for p in expected_common if "/profiles/" in p]), 4)
            seen = set()
            # All subsets of both radio groups, including omitted and multiple selections.
            for bits in range(32):
                modes = [i for i in range(3) if bits & (1 << i)]
                menus = [i for i in range(2) if bits & (8 << i)]
                selected = [f"0.0.{i}" for i in modes] + [f"0.1.{i}" for i in menus]
                _, rules, problems = fomod.choices(root, {}, selected)
                if len(modes) != 1 or len(menus) != 1:
                    self.assertTrue(problems, selected)
                    continue
                self.assertEqual(problems, [], selected)
                plan = fomod.mappings(rules, members, "")
                files = {row["destination"]: row["source"] for row in plan}
                self.assertEqual(len(plan), len(files))
                self.assertEqual(files.keys(), expected_common | {SETTINGS} | (MENU if menus[0] else set()))
                self.assertEqual(files[DLL], "00 Runtime/" + DLL)
                self.assertEqual(files[API], "00 Runtime/" + API)
                if menus[0]:
                    esp = z.read(files["LivingPhysiqueMCM.esp"])
                    self.assertEqual(esp[:4], b"TES4")
                    self.assertEqual(int.from_bytes(esp[20:22], "little"), 44)
                settings = json.loads(z.read(files[SETTINGS]))
                original = json.loads((RESOURCES / "settings.json").read_bytes())
                original["nutrition"]["mode"] = MODES[modes[0]]
                self.assertEqual(settings, original)
                seen.add((settings["nutrition"]["mode"], bool(menus[0])))
            self.assertEqual(seen, set(itertools.product(MODES, (False, True))))


if __name__ == "__main__":
    unittest.main()
