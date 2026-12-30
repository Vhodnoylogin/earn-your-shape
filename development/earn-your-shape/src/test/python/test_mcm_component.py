"""Check actual compiled optional MCM inputs without a DLL, package or game."""
from pathlib import Path
import argparse
import importlib.util
import os
import shutil
import struct
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
spec = importlib.util.spec_from_file_location("lp_package", ROOT / "tools/package.py")
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)


COMPONENT = Path(os.environ["LP_TEST_MCM"]).resolve(strict=True) if os.environ.get("LP_TEST_MCM") else None
SCRATCH = Path(os.environ["LP_TEST_SCRATCH"]).resolve(strict=True) if os.environ.get("LP_TEST_SCRATCH") else None


class ComponentTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if COMPONENT is None or SCRATCH is None:
            raise unittest.SkipTest("provide a compiled MCM and scratch directory")

    def test_actual_authored_outputs(self):
        files = package.mcm_payload(COMPONENT)
        self.assertEqual(set(files), {"LivingPhysiqueMCM.esp", "Scripts/LivingPhysique.pex", "Scripts/LivingPhysiqueMCM.pex"})
        self.assertIn(b"GetNutritionMode", files["Scripts/LivingPhysique.pex"])
        self.assertIn(b"SetNutritionMode", files["Scripts/LivingPhysique.pex"])
        for api in (b"GetActorScope", b"SetActorScope", b"ResetActorScope", b"ResetNutritionMode",
                    b"GetTravelInactivityPercent", b"SetTravelInactivityPercent", b"ResetTravelInactivityPercent"):
            for script in ("LivingPhysique", "LivingPhysiqueMCM"):
                self.assertIn(api, files[f"Scripts/{script}.pex"])
        for text in (b"Applies to", b"Player only", b"Player and followers", b"Player and all NPCs",
                     b"Custom (settings.json)", b"Fast travel inactivity", b"Riding gives no exercise"):
            self.assertIn(text, files["Scripts/LivingPhysiqueMCM.pex"])
        self.assertIn(b"SKI_ConfigBase", files["Scripts/LivingPhysiqueMCM.pex"])
        self.assertIn(b"Earn Your Shape", files["Scripts/LivingPhysiqueMCM.pex"])
        self.assertIn(b"Earn Your Shape Configuration", files["LivingPhysiqueMCM.esp"])
        self.assertIn(b"LivingPhysiqueMCMQuest", files["LivingPhysiqueMCM.esp"])
        esp = files["LivingPhysiqueMCM.esp"]
        self.assertEqual(struct.unpack_from("<H", esp, 20)[0], 44)
        group = 24 + struct.unpack_from("<I", esp, 4)[0]
        self.assertEqual((esp[group:group + 4], esp[group + 8:group + 12]), (b"GRUP", b"QUST"))
        quest = group + 24
        self.assertEqual(esp[quest:quest + 4], b"QUST")
        self.assertEqual(struct.unpack_from("<H", esp, quest + 20)[0], 44)

    def test_regular_plugin_and_matching_component_required(self):
        with tempfile.TemporaryDirectory(prefix="lp-mcm-package-test-", dir=SCRATCH) as value:
            directory = Path(value).resolve()
            self.assertTrue(directory.is_relative_to(SCRATCH))
            (directory / "Scripts").mkdir()
            for name in ("LivingPhysique", "LivingPhysiqueMCM"):
                shutil.copyfile(COMPONENT / "Scripts" / (name + ".pex"), directory / "Scripts" / (name + ".pex"))
            original = (COMPONENT / "LivingPhysiqueMCM.esp").read_bytes()
            esp = directory / "LivingPhysiqueMCM.esp"
            for flags in (1, 0x200, 0x400):
                changed = bytearray(original)
                struct.pack_into("<I", changed, 8, flags)
                esp.write_bytes(changed)
                with self.assertRaisesRegex(ValueError, "ordinary ESP"):
                    package.mcm_payload(directory)
            for old_version in (39, 43):
                changed = bytearray(original)
                struct.pack_into("<H", changed, 20, old_version)
                esp.write_bytes(changed)
                with self.assertRaisesRegex(ValueError, "Form 44"):
                    package.mcm_payload(directory)
            esp.write_bytes(original)
            (directory / "Scripts/LivingPhysique.pex").unlink()
            with self.assertRaises(ValueError):
                package.mcm_payload(directory)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--component", type=Path, required=True)
    parser.add_argument("--scratch", type=Path, required=True)
    args = parser.parse_args()
    COMPONENT = args.component.resolve(strict=True)
    SCRATCH = args.scratch.resolve(strict=True)
    unittest.main(argv=[sys.argv[0]])
