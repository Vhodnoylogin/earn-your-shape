"""Resolve CLAW's shared evaluator in place. Never copy or download CLAW sources."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys

MODULE = Path(__file__).resolve().parents[3]
PRODUCT = MODULE.parents[1]
MANIFEST = MODULE / "src/main/dependencies/projection-source.json"
HEADER = "include/Projection.h"
IMPLEMENTATION = "src/Projection.inl"
RECIPE = "src/CMakeLists.txt"


def load_manifest(path: Path = MANIFEST) -> dict:
    identity = json.loads(path.read_bytes())
    if not isinstance(identity, dict) or identity.get("schema") != 2:
        raise ValueError("Invalid CLAW projection manifest")
    revision = identity.get("revision") or identity.get("baseRevision")
    files = identity.get("files")
    if (identity.get("repository") != "https://github.com/Vhodnoylogin/claw" or
            not isinstance(revision, str) or not re.fullmatch("[0-9a-f]{40}", revision) or
            identity.get("directory") != "development/common part" or
            not isinstance(files, dict) or set(files) != {HEADER, IMPLEMENTATION, RECIPE} or
            any(not isinstance(v, str) or not re.fullmatch("[0-9a-f]{64}", v) for v in files.values())):
        raise ValueError("Invalid CLAW source identity")
    return identity


def resolve(source: Path | None = None, *, release: bool = False,
            manifest: Path = MANIFEST, product: Path = PRODUCT) -> tuple[Path, dict]:
    """Prefer an explicit location, then CLAW_COMMON, then the sibling checkout."""
    expected = load_manifest(manifest)
    root = Path(source or os.environ.get("CLAW_COMMON") or
                product.parent / "claw" / expected["directory"]).expanduser().resolve()
    files = {}
    for name, digest in expected["files"].items():
        path = root / name
        if not path.is_file():
            raise ValueError(f"Missing {path}. Check out CLAW alongside Living Physique or set CLAW_COMMON.")
        files[name] = hashlib.sha256(path.read_bytes()).hexdigest()
        # Always check the interface and the build script before running any CMake
        # from the checkout. Local experiments may change only the implementation.
        if files[name] != digest and (release or name != IMPLEMENTATION):
            raise ValueError(f"Unreviewed CLAW input: {path}")
    receipt = {**expected, "files": files}
    if files != expected["files"]:
        receipt.update(revision=None, reviewed=False)
    return root, receipt


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-dir", type=Path, help="Path to CLAW's development/common part")
    parser.add_argument("--receipt", type=Path, help="Record the actual files used in this build")
    parser.add_argument("--release", action="store_true", help="Require all reviewed release digests")
    args = parser.parse_args()
    try:
        root, receipt = resolve(args.source_dir, release=args.release)
        if args.receipt:
            args.receipt.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8", newline="\n")
        print(root.as_posix())
        return 0
    except (ValueError, OSError) as error:
        print(f"Projection dependency failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
