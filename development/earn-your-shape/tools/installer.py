"""Build the three selectable starting configurations from the one player default."""
from __future__ import annotations

import json
from pathlib import Path
import xml.etree.ElementTree as ET

SETTINGS = "SKSE/Plugins/LivingPhysique/settings.json"
MODES = ("off", "standalone", "survival")
PROFILE_DIR = "SKSE/Plugins/LivingPhysique/profiles/"
TRAINING = ("standard", "regional")
MENU = {"LivingPhysiqueMCM.esp", "Scripts/LivingPhysiqueMCM.pex"}


def mode_settings(template: bytes, mode: str) -> bytes:
    data = json.loads(template)
    if mode not in MODES or data["nutrition"]["mode"] != "off":
        raise ValueError("Expected an installer mode and the muscle-only default")
    data["nutrition"]["mode"] = mode
    return (json.dumps(data, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def info(version: str) -> bytes:
    document = ET.Element("fomod")
    for key, value in (
        ("Name", "Earn Your Shape"),
        ("Author", "Vhodnoylogin"),
        ("Version", version),
        ("Website", "https://www.nexusmods.com/skyrimspecialedition/mods/198750"),
        ("Id", "198750"),
        ("Description", "Training and optional nutrition for Skyrim SE, AE and VR. "
         "Requires the matching SKSE, Address Library, RaceMenu BodyMorph and a body with morphs. "
         "SkyUI enables the in-game menu. See 00 Runtime/USER.md for download links."),
    ):
        ET.SubElement(document, key).text = value
    ET.indent(document)
    return ET.tostring(document, encoding="utf-8", xml_declaration=True)


def assemble(files: dict[str, bytes], version: str, config: Path, *,
             variants: dict[str, bytes]) -> dict[str, bytes]:
    """Keep the API and the DLL common. Only the menu ESP and its script are optional."""
    required = MENU | {SETTINGS, "Scripts/LivingPhysique.pex", "SKSE/Plugins/LivingPhysique.dll"}
    if missing := required - files.keys():
        raise ValueError(f"Incomplete game build: {sorted(missing)}")
    if not variants or not variants.keys() <= {"himbo", "cbbe", "3ba"}:
        raise ValueError("Expected regional body profiles")
    members = {}
    # Each plan installs one copy at its normal path. No overwrite priorities.
    alternate = {f"{PROFILE_DIR}{family}.json": data for family, data in variants.items()}
    for path, data in alternate.items():
        if path not in files or not data:
            raise ValueError(f"Incomplete regional profile pair for {path}")
        members[f"30 Training/standard/{path}"] = files[path]
        members[f"30 Training/regional/{path}"] = data
    for path, data in files.items():
        if path != SETTINGS and path not in alternate:
            directory = "20 SkyUI" if path in MENU else "00 Runtime"
            members[f"{directory}/{path}"] = data
    for mode in MODES:
        members[f"10 Modes/{mode}/{SETTINGS}"] = mode_settings(files[SETTINGS], mode)
    members["fomod/ModuleConfig.xml"] = config.read_bytes()
    members["fomod/info.xml"] = info(version)
    return members
