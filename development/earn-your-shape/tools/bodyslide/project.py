"""Create a sibling BodySlide project, leaving the user's installed set untouched."""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path, PureWindowsPath
from xml.etree import ElementTree as ET

import numpy as np

from osd import expand, read_osd, write_osd
from sculpt import DETAILS, channels, sculpt


@dataclass(frozen=True)
class Template:
    osp: str
    title: str
    body: str
    vertices: int
    folder: str
    nif: str


TEMPLATES = {
    "himbo": Template("HIMBO.osp", "HIMBO Body - Vanilla High Poly Nevernude",
                      "HIMBO - Body HP", 11712, r"HIMBO Body\Vanilla", "Vanilla HP NeverNude.nif"),
    "cbbe": Template("CBBE.osp", "CBBE NeverNude", "CBBE", 13554, "CBBE", "CBBE NeverNude.nif"),
    "3ba": Template("SE 3BBB Amazing NeverNude.osp", "CBBE 3BBB Amazing NeverNude",
                    "3BA", 18436, "SE 3BBB Amazing", "CBBE 3BBB Amazing NeverNude.nif"),
}


def local_file(roots, *parts):
    relative = Path(*(part for text in parts for part in PureWindowsPath(text).parts))
    if any(x in ("..", ".") or ":" in x or "\\" in x for x in relative.parts) or relative.is_absolute():
        raise ValueError("Expected a relative BodySlide path")
    for root in roots:
        file = (root / relative).resolve()
        if file.is_relative_to(root) and file.is_file():
            return file
    raise ValueError(f"Missing {relative} in the specified BodySlide roots")


def read_set(roots, template: Template):
    document = ET.parse(local_file(roots, "SliderSets", template.osp))
    sets = [s for s in document.findall("SliderSet") if s.get("name") == template.title]
    if len(sets) != 1:
        raise ValueError(f"Expected exactly one {template.title} project")
    project = sets[0]
    output = "malebody" if template.body == "HIMBO - Body HP" else "femalebody"
    if (project.findtext("DataFolder") != template.folder or project.findtext("SourceFile") != template.nif
            or project.findtext("OutputPath") != r"meshes\actors\character\character assets"
            or project.findtext("OutputFile") != output):
        raise ValueError("Unexpected body source or output path")
    sliders = [s.get("name", "").lower() for s in project.findall("Slider")]
    if len(sliders) != len(set(sliders)) or any(not s or s.startswith("eys_") for s in sliders):
        raise ValueError("Duplicate or already edited sliders")
    return project


def xml(root):
    ET.indent(root, space="    ")
    return ET.tostring(root, encoding="utf-8", xml_declaration=True) + b"\n"


def offsets(roots, template, project, model, names):
    """Resolve only the body and built-in underwear, never an installed output TRI."""
    files = {}
    for shape in project.findall("Shape"):
        key = shape.get("target")
        if shape.text not in (template.body, "HIMBO - Boxers", "Bra", "Panty"):
            continue
        if not key or shape.text not in model.shapes:
            raise ValueError(f"Missing source shape {shape.text}")
        xyz = model.shapes[shape.text].verts
        if not np.isfinite(xyz).all() or (shape.text == template.body and len(xyz) != template.vertices):
            raise ValueError(f"Unexpected unzapped reference geometry for {shape.text}")
        sources, data = {}, {}
        for slider in project.findall("Slider"):
            name = slider.get("name")
            if name not in names:
                continue
            links = [d for d in slider.findall("Data") if d.get("target") == key]
            if not links:
                continue
            if (len(links) != 1 or any(slider.get(k, "false") != "false" for k in ("invert", "zap", "uv"))
                    or slider.get("small") != "0" or slider.get("big") != "0"):
                raise ValueError(f"Unexpected source definition for {name}")
            link = links[0]
            folder = template.folder if link.get("local") == "true" else shape.get("DataFolder", template.folder)
            file, separator, field = (link.text or "").partition("\\")
            if not separator or not file.endswith(".osd") or not field or link.get("name") != field:
                raise ValueError(f"Unexpected OSD link for {name}")
            path = local_file(roots, "ShapeData", folder, file)
            if path not in files:
                files[path] = read_osd(path.read_bytes())
            rows = files[path].get(field.encode("ascii"))
            if rows is None:
                raise ValueError(f"Missing {field} in {path.name}")
            sources[name] = expand(rows, len(xyz))
            data[name] = link
        yield shape.text, key, xyz, sources, data


def variant(roots, family, model):
    template = TEMPLATES[family]
    project = read_set(roots, template)
    male = family == "himbo"
    names = channels(male)
    sources = (*names, "TorsoRibsDefinition") if male else names
    title = "Earn Your Shape - " + template.title
    project.set("name", title)
    stem = "EYS-" + family
    extras = {name: ET.Element("Slider", name=name, invert="false", small="0", big="0") for name in DETAILS}
    fields, covered = {}, False
    for shape, target, xyz, old, links in offsets(roots, template, project, model, sources):
        body_faces = model.shapes[shape].tris if shape == template.body else None
        changed, added = sculpt(xyz, old, male, body_faces)
        if shape == template.body:
            if set(changed) != set(names) or added.keys() != DETAILS.keys():
                raise ValueError("Some reference fields are missing or have no effect on this body")
            covered = True
        for name, delta in (changed | added).items():
            if name in extras:
                link = ET.SubElement(extras[name], "Data", name=target + name, target=target)
            else:
                link = links[name]
            field = link.get("name")
            if field in fields:
                raise ValueError(f"Duplicate OSD key {field}")
            fields[field] = delta
            link.set("local", "true")
            link.text = f"{stem}.osd\\{field}"
    if not covered:
        raise ValueError("Reference body not found")
    project.extend(extras.values())
    root = ET.Element("SliderSetInfo", version="1")
    root.append(project)
    groups = ET.Element("SliderGroups")
    for group in ("HIMBO" if male else "CBBE", f"EYS {family.upper()}"):
        ET.SubElement(ET.SubElement(groups, "Group", name=group), "Member", name=title)
    return {
        Path("SliderSets", stem + ".osp"): xml(root),
        Path("SliderGroups", stem + ".xml"): xml(groups),
        Path("ShapeData", *PureWindowsPath(template.folder).parts, stem + ".osd"): write_osd(fields),
    }
