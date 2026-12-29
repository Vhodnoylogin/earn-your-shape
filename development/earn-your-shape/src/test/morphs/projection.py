"""Drive the unmodified 0.3.0 editor through the existing LPST test transport."""
from __future__ import annotations

import hashlib
import json
import shutil
import subprocess
import sys
from copy import deepcopy
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE.parents[1] / "main" / "resources"
TESTS = HERE.parent / "python"
sys.path.insert(0, str(TESTS))
from live_modes.projection_oracle import REGIONS, projection_state

PINS = {
    "catalog.js": "7c190a91d2ab5e9f2e9ed19c24c7fe4cf20ecfe16f53b164b1b773fa9a954a67",
    "kernel.js": "551bb4abd24c51a8ba9fe0cee2056b1a76bb4c0a95a51b946f6fa3c1337a2e46",
    "workbench.js": "2a807ac3dfff9e63048a5e2dd0ab12af4728b0e62563128de636b977e4c9d30a",
    "preview-geometry.js": "4df24cd04db0891c45657f0b97ab4475a8e8b68b63b89d45f0165a489fecb97c",
}


def sha(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def profile(name: str) -> dict:
    if name not in {"himbo", "cbbe", "3ba"}:
        raise ValueError("Expected himbo, cbbe or 3ba")
    return json.loads((DATA / "profiles" / (name + ".json")).read_bytes())


def _call(editor: Path, requests: list[dict]) -> list[dict]:
    node = shutil.which("node")
    if node is None:
        raise ValueError("Node.js is required by the existing workbench transport")
    cmd = [node, str(TESTS / "live_modes" / "wasm_oracle.cjs"), str(editor.resolve())]
    lines = "".join(json.dumps(r, separators=(",", ":")) + "\n" for r in requests)
    result = subprocess.run(cmd, input=lines, text=True, encoding="utf-8",
                            capture_output=True, timeout=120, check=True)
    rows = [json.loads(line) for line in result.stdout.splitlines()]
    if len(rows) != len(requests) or any(r["ok"] is not True for r in rows):
        raise ValueError("Unexpected number or status of workbench replies")
    return rows


def check_editor(editor: Path):
    for file, expected in PINS.items():
        if sha(editor / file) != expected:
            raise ValueError("Unrecognised 0.3.0 editor input " + file)


def project(editor: Path, body: dict, samples: list[tuple]) -> list[dict]:
    """Use LP's real layer reduction, signed responses, bounds and rounding."""
    check_editor(editor)
    settings = json.loads((DATA / "settings.json").read_bytes())
    settings["nutrition"]["mode"] = "standalone"
    settings["maleProfile"] = settings["femaleProfile"] = body["id"]
    request = {"schema": 1, "profile": body["id"],
               "config": {"settings": settings, "profiles": [body]}}
    initial = _call(editor, [dict(request, op="initial", day=0)])[0]["state"]
    names = {item["name"] for item in body["outputs"]}
    values = []
    for start in range(0, len(samples), 768):
        batch = samples[start:start + 768]
        requests = [dict(request, op="evaluate", state=projection_state(initial, row[:-1], row[-1]))
                    for row in batch]
        for row, reply in zip(batch, _call(editor, requests), strict=True):
            inputs = tuple(reply["regions"][name]["condition"] for name in REGIONS)
            if (*inputs, reply["nutrition"]["reserve"]) != tuple(row) or set(reply["morphs"]) != names:
                raise ValueError("Workbench changed the test conditions or morph names")
            values.append(reply["morphs"])
    return values


def with_controls(body: dict, *controls: tuple[str, str, float, float]) -> dict:
    """Add original LP mappings for existing controls to an in-memory profile."""
    candidate = deepcopy(body)
    for output, region, below, above in controls:
        if region not in REGIONS or not below <= 0 <= above:
            raise ValueError("Invalid control")
        if any(o["name"].lower() == output.lower() for o in candidate["outputs"]):
            raise ValueError("Duplicate morph")
        candidate["outputs"].append({"name": output, "minimum": below, "maximum": above})
        candidate["matrices"]["athletic"]["rows"].append(
            {"output": output, "below": {region: below}, "above": {region: above}})
    return candidate
