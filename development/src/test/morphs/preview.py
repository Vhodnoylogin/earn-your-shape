"""Build a local calibration file for the published Living Physique editor."""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from cases import EXTRA, cases
from projection import DATA, HERE, check_editor, sha


def payload() -> dict:
    ids = (*EXTRA, "bhunp", "unp")
    stock = [json.loads((DATA / "profiles" / f"{key}.json").read_bytes()) for key in ids]
    additions = []
    for key, controls in EXTRA.items():
        variant = cases(key)["extra"]
        variant["id"] = key + "-regional"
        names = " + ".join(row[0] for row in controls)
        variant["description"] = (
            f"LP 0.3.0 preview only. {key.upper()} with {names}. "
            "Requires these controls in your TRI. No in-game qualification.")
        additions.append(variant)
    settings = json.loads((DATA / "settings.json").read_bytes())
    return {"profile": additions[0]["id"], "config": {"settings": settings, "profiles": stock + additions},
            "previewMode": "calibration",
            "previewScenario": dict(activity="swim", days=30, units=600, food=0, rest=0)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor", type=Path, required=True, help="extracted 0.3.0 LP editor")
    parser.add_argument("--output", type=Path, required=True, help="new research JSON file")
    args = parser.parse_args()
    node = shutil.which("node")
    if not node or args.output.suffix.lower() != ".json":
        parser.error("Expected Node.js in PATH and a .json destination")
    check_editor(args.editor)
    text = json.dumps(payload(), indent=2, allow_nan=False) + "\n"
    subprocess.run([node, str(HERE / "check-preview.cjs"), str(args.editor.resolve())],
                   text=True, encoding="utf-8", input=text, timeout=30, check=True)
    with args.output.open("x", encoding="utf-8", newline="\n") as out:
        out.write(text)
    print(sha(args.output), args.output.name)


if __name__ == "__main__":
    main()
