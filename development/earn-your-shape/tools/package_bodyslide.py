"""Build the optional offline generator without any installed or generated assets."""
from __future__ import annotations

import argparse
from hashlib import sha256

from build import MODULE, ROOT, output_path
from package import read_required
from release_zip import write_verified


def generator():
    """Keep source-relative imports and resource lookups identical after extraction."""
    members = {
        "LICENSE": read_required(ROOT / "LICENSE"),
        "README.ru.md": read_required(MODULE / "docs/bodyslide.ru.md"),
    }
    for folder, files in (
        ("tools/bodyslide", ("prepare.py", "profiles.py", "project.py", "sculpt.py",
                            "accents.py", "contours.py", "definition.py", "osd.py")),
        ("tools/regional", ("profiles.py", "preview.py")),
        ("src/main/resources/profiles", ("himbo.json", "cbbe.json", "3ba.json")),
    ):
        for name in files:
            file = MODULE / folder / name
            members[file.relative_to(ROOT).as_posix()] = read_required(file)
    return members


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True)
    output = output_path(parser.parse_args().output)
    write_verified(output, generator())
    print(f"{sha256(output.read_bytes()).hexdigest()}  {output.name}")
