"""Build the three selectable starting configurations from the one player default."""
from __future__ import annotations

import json
from pathlib import Path
import xml.etree.ElementTree as ET

SETTINGS = "SKSE/Plugins/LivingPhysique/settings.json"
MODES = ("off", "standalone", "survival")
MENU = {"LivingPhysiqueMCM.esp", "Scripts/LivingPhysiqueMCM.pex"}


def mode_settings(template: bytes, mode: str) -> bytes:
    data = json.loads(template)
    if mode not in MODES or data["nutrition"]["mode"] != "off":
        raise ValueError("Expected an installer mode and the muscle-only default")
    data["nutrition"]["mode"] = mode
    return (json.dumps(data, indent=2, ensure_ascii=False) + "\n").encode("utf-8")


def info(version: str, regional: bool = False) -> bytes:
    document = ET.Element("fomod")
    for key, value in (
        ("Name", "Living Physique - Regional Preview" if regional else "Living Physique"),
        ("Author", "Vhodnoylogin"),
        ("Version", version),
        ("Website", "https://www.nexusmods.com/skyrimspecialedition/mods/198750"),
        ("Id", "198750"),
        ("Description", "Regional muscle preview. Use a separate save. Version 0.3.0 cannot read regional saves."
         if regional else "Exercise, muscle loss and optional nutrition for Skyrim Special Edition."),
    ):
        ET.SubElement(document, key).text = value
    ET.indent(document)
    return ET.tostring(document, encoding="utf-8", xml_declaration=True)


def assemble(files: dict[str, bytes], version: str, config: Path, *,
             regional: bool = False) -> dict[str, bytes]:
    """Keep the API and the DLL common. Only the menu ESP and its script are optional."""
    required = MENU | {SETTINGS, "Scripts/LivingPhysique.pex", "SKSE/Plugins/LivingPhysique.dll"}
    if missing := required - files.keys():
        raise ValueError(f"Incomplete game build: {sorted(missing)}")
    members = {}
    for path, data in files.items():
        if path != SETTINGS:
            directory = "20 SkyUI" if path in MENU else "00 Runtime"
            members[f"{directory}/{path}"] = data
    for mode in MODES:
        members[f"10 Modes/{mode}/{SETTINGS}"] = mode_settings(files[SETTINGS], mode)
    module = config.read_bytes()
    if regional:
        preview = ET.fromstring(module)
        preview.find("moduleName").text = "Living Physique - Regional Preview (use a separate save)"
        module = ET.tostring(preview, encoding="utf-8", xml_declaration=True)
    members["fomod/ModuleConfig.xml"] = module
    members["fomod/info.xml"] = info(version, regional)
    return members
