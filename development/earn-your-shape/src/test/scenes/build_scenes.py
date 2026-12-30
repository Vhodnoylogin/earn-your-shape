"""Compile stand-alone EYS test archives. No installation, profile or game access."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import subprocess
import sys
import tempfile

import scene_actors
from scene_catalog import ACTORS, SCENES, filename, members

HERE = Path(__file__).resolve().parent
TEST = HERE.parent
MODULE = TEST.parents[1]
sys.path.insert(0, str(MODULE))
try:
    from tools.build import clean_pex, output_path
    from tools.release_zip import write_verified
finally:
    del sys.path[0]


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def normalize_pex(data: bytes, name: str) -> bytes:
    """Caprica may put an absolute PSC path in the PEX source field."""
    end = 18 + int.from_bytes(data[16:18], "big")
    source = PureWindowsPath(data[18:end].decode("utf-8")).name
    if source != name + ".psc":
        raise ValueError(f"Wrong PEX source for {name}")
    short = source.encode("ascii")
    return clean_pex(data[:16] + len(short).to_bytes(2, "big") + short + data[end:], name)


def compile_scripts(scripts, compiler: Path, imports: Path, work: Path, run):
    """Compile only named helpers. SDK, EYS and native declarations are imports only."""
    sources = work / "src"
    output = work / "bin"
    sources.mkdir()
    output.mkdir()
    flags = HERE / "scene.flg"
    inputs = sorted(imports.glob("*.psc"))
    if not inputs:
        raise ValueError("Expected a directory of Papyrus SDK imports")
    inputs.append(MODULE / "src/main/papyrus/LivingPhysique.psc")
    inputs.extend(sorted((TEST / "papyrus/imports").glob("*.psc")))
    for name in scripts:
        folder = scene_actors.FIXTURE if name == scene_actors.SCRIPT else TEST / "papyrus"
        inputs.append(folder / (name + ".psc"))
    captured = {}
    for path in inputs:
        data = path.read_bytes()
        dest = sources / path.name
        if dest.exists():
            raise ValueError(f"Conflicting compiler input {path.name}")
        dest.write_bytes(data)
        captured[path.name] = sha(data)

    binaries = {}
    for name in scripts:
        run([compiler, "--ignorecwd", "--game", "skyrim", "--async-read", "0", "--async-write", "0",
             "--flags", flags, "--import", sources, "--output", output, sources / (name + ".psc")], name)
        binaries[name] = normalize_pex((output / (name + ".pex")).read_bytes(), name)
    return binaries, {"compilerSha256": sha(compiler.read_bytes()), "flagsSha256": sha(flags.read_bytes()),
                      "sources": captured}


def write_scene(folder: Path, scene: str, contents: dict[str, bytes]) -> dict:
    if set(contents) != members(scene):
        raise ValueError(f"Unexpected or missing members for {scene}")
    for name, data in contents.items():
        if name == scene_actors.PLUGIN:
            scene_actors.verify(data)
        elif clean_pex(data, Path(name).stem) != data:
            raise ValueError(f"Noncanonical PEX metadata in {name}")
    path = folder / filename(scene)
    write_verified(path, contents)
    return {"file": path.name, "sha256": sha(path.read_bytes()),
            "members": {key: sha(value) for key, value in sorted(contents.items())}}


def build(args, work: Path):
    env = dict(os.environ, TEMP=str(work), TMP=str(work), DOTNET_CLI_TELEMETRY_OPTOUT="1")

    def run(command, label):
        result = subprocess.run(command, cwd=work, env=env, capture_output=True, timeout=75)
        if result.returncode:
            reason = (result.stdout + result.stderr).decode("utf-8", errors="replace")
            raise RuntimeError(f"{label} failed ({result.returncode}): {reason[-1600:]}")

    scripts = sorted({script for scene in args.scene for script in SCENES[scene]})
    binaries, inputs = compile_scripts(scripts, args.compiler.resolve(strict=True),
                                       args.imports.resolve(strict=True), work, run)
    report = {"schemaVersion": 1, "verification": "offline", "papyrus": inputs, "scenes": {}}
    dist = work / "dist"
    for scene in args.scene:
        contents = {f"Scripts/{name}.pex": binaries[name] for name in SCENES[scene]}
        if scene == ACTORS:
            plugin, report["actors"] = scene_actors.build(
                work, run, claw=args.claw.resolve(strict=True), spriggit=args.spriggit.resolve(strict=True),
                cache=args.translation_cache.resolve(strict=True))
            contents[scene_actors.PLUGIN] = plugin
        report["scenes"][scene] = write_scene(dist, scene, contents)
    (dist / "scenes.json").write_text(json.dumps(report, indent=2, sort_keys=True) + "\n",
                                      encoding="utf-8", newline="\n")
    sums = [f"{sha(path.read_bytes())}  {path.name}\n" for path in sorted(dist.iterdir())]
    (dist / "SHA256SUMS.txt").write_text("".join(sums), encoding="ascii", newline="\n")
    return dist


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scene", choices=SCENES, action="append", help="Repeat to select scenes. Default: all.")
    parser.add_argument("--out", required=True, help="Fresh output directory")
    parser.add_argument("--compiler", type=Path, required=True, help="Caprica executable")
    parser.add_argument("--imports", type=Path, required=True, help="Papyrus SDK directory")
    parser.add_argument("--claw", type=Path, help="Local CLAW repository containing the shared actor source")
    parser.add_argument("--spriggit", type=Path, help="Spriggit executable")
    parser.add_argument("--translation-cache", type=Path, help="Spriggit.Yaml.Skyrim/0.41.0 with .store")
    args = parser.parse_args(argv)
    args.scene = list(dict.fromkeys(args.scene or SCENES))
    if ACTORS in args.scene and not (args.claw and args.spriggit and args.translation_cache):
        parser.error("ActorIntegration requires --claw, --spriggit and --translation-cache")
    out = output_path(args.out)
    if out.exists():
        raise FileExistsError(f"Use a fresh destination: {out}")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="eys-", dir=out.parent) as folder:
        build(args, Path(folder)).rename(out)
    print(f"Built {len(args.scene)} test archives in {out}")


if __name__ == "__main__":
    main()
