"""Create temporary BodySlide test groups and single-slider presets. Never install these."""
from __future__ import annotations

import argparse
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/bodyslide"))
from project import TEMPLATES, xml
from sculpt import DETAILS

# Deliberately use different values at the two weight endpoints.
SIZES = {"small": 45, "big": 100}


def write_probes(folder: Path):
    groups = ET.Element("SliderGroups")
    presets = ET.Element("SliderPresets")
    for family, template in TEMPLATES.items():
        group = ET.SubElement(groups, "Group", name="EYS Source " + family)
        ET.SubElement(group, "Member", name=template.title)
        for name in DETAILS:
            preset = ET.SubElement(presets, "Preset", name=f"Probe {family} {name}",
                                   set="Earn Your Shape - " + template.title)
            ET.SubElement(preset, "Group", name="EYS " + family.upper())
            for side, value in SIZES.items():
                ET.SubElement(preset, "SetSlider", name=name, size=side, value=str(value))
    for root in groups, presets:
        with (folder / root.tag / "EYS-sources.xml").open("xb") as stream:
            stream.write(xml(root))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scratch", type=Path)
    args = parser.parse_args()
    for subdir in ("SliderGroups", "SliderPresets"):
        (args.scratch / subdir).mkdir(parents=True, exist_ok=True)
    write_probes(args.scratch)
