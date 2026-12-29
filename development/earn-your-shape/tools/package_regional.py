"""Make the separate offline wardrobe toolkit from an explicit allowlist."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from build import MODULE, ROOT, local_path, output_path
from package import read_required
from release_zip import write_verified

SCRIPTS = ("alignment", "build", "clearance", "flexion", "meshes", "movement", "profiles", "trajectories", "wardrobe")


def toolkit(native: Path) -> dict[str, bytes]:
    """Only LP's program, settings, own test sequence and required notices."""
    if native.name != "earn-your-shape-workbench-cli.exe" or not read_required(native).startswith(b"MZ"):
        raise ValueError("Choose the built x64 earn-your-shape-workbench-cli.exe")
    source = MODULE
    resources = source / "src/main/resources"
    tool = source / "tools/regional"
    contents = {
        "LICENSE": read_required(ROOT / "LICENSE"),
        "README.ru.md": read_required(source / "docs/regional-muscles.ru.md"),
        "Check-Wardrobe.ps1": read_required(tool / "Check-Wardrobe.ps1"),
        "plan.example.json": read_required(tool / "plan.example.json"),
        native.name: read_required(native),
    }
    for name in SCRIPTS:
        filename = "development/earn-your-shape/tools/regional/" + name + ".py"
        contents[filename] = read_required(ROOT / filename)
    for name in ("main/resources/settings.json", "test/resources/stock-pacing.json",
                 "test/python/live_modes/wasm_oracle.cjs", "main/dependencies/projection-source.json",
                 "main/resources/profiles/himbo.json", "main/resources/profiles/cbbe.json",
                 "main/resources/profiles/3ba.json"):
        contents["development/earn-your-shape/src/" + name] = read_required(source / "src" / name)
    licenses = resources / "licenses"
    expected = {r["file"]: r["sha256"] for r in json.loads(read_required(licenses / "provenance.json"))["files"]}
    for name in ("CLAW-LICENSE.txt", "nlohmann-json-LICENSE.MIT.txt"):
        raw = read_required(licenses / name)
        if hashlib.sha256(raw).hexdigest() != expected[name]:
            raise ValueError(f"Notice differs from reviewed source: {name}")
        contents["NOTICES/" + name] = raw
    return contents


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", required=True)
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    output = output_path(args.output)
    write_verified(output, toolkit(local_path(args.native)))
    print(f"{hashlib.sha256(output.read_bytes()).hexdigest()}  {output.name}")
