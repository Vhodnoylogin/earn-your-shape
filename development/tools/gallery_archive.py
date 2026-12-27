"""Build the portable Skyrim gallery ZIP directly from the two selected exports."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile

from build import output_path
from release_zip import write_verified

TOOLS = Path(__file__).resolve().parent / "gallery"
PUBLIC = ("index.html", "compare.js", "compare.css", "metrics.js")
FRAME = re.compile(r"frames/(neutral|trained|rested|balanced|surplus)-(front|angle|side|back|full)\.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("series", type=Path)
    parser.add_argument("food", type=Path)
    parser.add_argument("output")
    args = parser.parse_args()
    archive = output_path(args.output)
    if archive.exists() or archive.suffix.lower() != ".zip":
        parser.error("Use a new ZIP path")
    archive.parent.mkdir(exist_ok=True, parents=True)
    # Regenerate into a clean directory. A private measurements file, save,
    # log or browser screenshot from an existing work folder must never ship.
    with tempfile.TemporaryDirectory(dir=archive.parent) as temp:
        viewer = Path(temp) / "viewer"
        subprocess.run(["node", TOOLS / "game.cjs", args.series, args.food, viewer], check=True)
        members = {}
        for file in viewer.rglob("*"):
            if file.is_dir():
                continue
            name = file.relative_to(viewer).as_posix()
            if file.is_symlink() or not (name in PUBLIC or FRAME.fullmatch(name)):
                raise ValueError(f"Unexpected gallery output: {name}")
            members[name] = file.read_bytes()
        if not set(PUBLIC).issubset(members) or len(members) == len(PUBLIC):
            raise ValueError("Incomplete comparison viewer")
        write_verified(archive, members, level=3)
    print(archive, hashlib.sha256(archive.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
