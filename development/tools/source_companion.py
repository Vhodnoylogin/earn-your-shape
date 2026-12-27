"""Create one inspectable corresponding-source ZIP from HEAD and the reviewed inputs."""
from __future__ import annotations

import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from build import ROOT, output_path
from build_dependencies import verified_inputs

sys.path.insert(0, str(ROOT / "development/src/main/python"))
from projection import resolve


def digest(value: bytes) -> str:
    return hashlib.sha256(value).hexdigest()


def git(*arguments: str) -> bytes:
    return subprocess.check_output(["git", *arguments], cwd=ROOT)


def collect(upstream: Path, common: Path | None) -> dict[str, bytes]:
    revision = git("rev-parse", "--verify", "HEAD^{commit}").decode().strip()
    paths = ["CMakeLists.txt", ".gitignore", ".gitattributes", "README.md", "LICENSE", "development"]
    if git("status", "--porcelain", "--", *paths):
        raise ValueError("Commit the intended release files before packaging source")
    with ZipFile(io.BytesIO(git("archive", "--format=zip", revision, "--", *paths))) as source:
        files = {item.filename: source.read(item) for item in source.infolist() if not item.is_dir()}
    version = re.search(rb"project\(LivingPhysique VERSION ([0-9.]+) LANGUAGES CXX\)", files["CMakeLists.txt"])
    if not version:
        raise ValueError("Missing product version")
    for name, expected in verified_inputs(upstream).items():
        data = (upstream / name).read_bytes()
        if digest(data) != expected:
            raise ValueError(f"Dependency changed during packaging: {name}")
        files["upstream/" + name] = data

    # Supply the code compiled into the DLL to the recipient. This never
    # creates a CLAW source tree in the LP checkout or the runtime package.
    directory, identity = resolve(common, release=True)
    if identity != json.loads(files["development/src/main/dependencies/projection-source.json"]):
        raise ValueError("CLAW identity differs from the committed source")
    for name, expected in identity["files"].items():
        data = (directory / name).read_bytes()
        if digest(data) != expected:
            raise ValueError(f"CLAW source changed during packaging: {name}")
        files["external/claw/" + identity["directory"] + "/" + name] = data
    files["external/claw/LICENSE"] = files["development/src/main/resources/licenses/CLAW-LICENSE.txt"]

    forbidden = {".exe", ".dll", ".esp", ".pex", ".nif", ".tri", ".dds", ".bsa", ".zip", ".7z",
                 ".rar", ".log", ".dmp", ".skse", ".ess", ".pdb", ".obj", ".pyc"}
    if len({n.casefold() for n in files}) != len(files):
        raise ValueError("Duplicate case-insensitive archive paths")
    hashes = {}
    for name, data in sorted(files.items()):
        if (Path(name).suffix.lower() in forbidden or name.endswith("build.local.json") or
                name.startswith("/") or "\\" in name or ":" in name or ".." in name.split("/") or
                data.startswith((b"PK\x03\x04", b"7z\xbc\xaf\x27\x1c", b"Rar!"))):
            raise ValueError(f"Unexpected source companion member: {name}")
        hashes[name] = digest(data)
    receipt = dict(product="Living Physique", version=version[1].decode(), origin=revision,
                   projection=identity, files=hashes)
    files["SOURCE.json"] = (json.dumps(receipt, indent=2) + "\n").encode()
    return files


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--upstream", type=Path, required=True, help="Reviewed expanded dependency tree")
    parser.add_argument("--projection-dir", type=Path)
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    output = output_path(args.output)
    if output.suffix.lower() != ".zip":
        parser.error("Choose a new ZIP file")
    files = collect(args.upstream.resolve(strict=True), args.projection_dir)
    stream = io.BytesIO()
    with ZipFile(stream, "w") as archive:
        for name, data in sorted(files.items()):
            entry = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            entry.create_system = 0
            entry.external_attr = 0x20
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(stream) as check:
        if len(check.infolist()) != len(files) or any(check.read(k) != v for k, v in files.items()):
            raise ValueError("Source verification failed")
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("xb") as dest:
        dest.write(stream.getvalue())
    print(f"{output}  {len(files)} files  {digest(output.read_bytes())}")


if __name__ == "__main__":
    main()
