"""Build the source companion's native dependencies offline from an x64 MSVC shell."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

from build import ROOT, output_path

INPUTS_SHA256 = "18aff73c0b0f1f0e8188f5bf5352d5b47da9d498cbaf38644956d92c5a76e443"
SKEE = "875410dd22230f76a014a6841004e7d346f5fa1c748cfff695f9f495234da277"
PROJECTS = {
    "directxmath": ["BUILD_XDSP=OFF", "BUILD_SHMATH=OFF"],
    "directxtk": ["BUILD_TOOLS=OFF"],
    "fmt": ["FMT_DOC=OFF", "FMT_TEST=OFF", "FMT_FUZZ=OFF", "FMT_INSTALL=ON"],
    "nlohmann-json": ["JSON_BuildTests=OFF", "JSON_CI=OFF", "JSON_Install=ON"],
    "rapidcsv": ["RAPIDCSV_BUILD_TESTS=OFF"],
    "spdlog": ["SPDLOG_FMT_EXTERNAL=ON", "SPDLOG_BUILD_ALL=OFF", "SPDLOG_BUILD_EXAMPLE=OFF",
               "SPDLOG_BUILD_EXAMPLE_HO=OFF", "SPDLOG_BUILD_TESTS=OFF", "SPDLOG_BUILD_TESTS_HO=OFF",
               "SPDLOG_BUILD_BENCH=OFF", "SPDLOG_INSTALL=ON", "SPDLOG_NO_TZ_OFFSET=ON"],
}


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verified_inputs(inputs: Path) -> dict[str, str]:
    inventory = inputs / "inputs.json"
    if sha(inventory) != INPUTS_SHA256:
        raise ValueError("The source companion's dependency inventory differs from this release")
    files = json.loads(inventory.read_bytes())["files"]
    actual = {p.relative_to(inputs).as_posix(): sha(p) for p in inputs.rglob("*")
              if p.is_file() and p != inventory}
    if files != actual:
        raise ValueError("The extracted upstream sources differ from their inventory")
    return {**files, "inputs.json": INPUTS_SHA256}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inputs", type=Path, default=ROOT / "upstream")
    parser.add_argument("--work", default="target/deps")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--skee-header", type=Path, required=True)
    args = parser.parse_args()
    inputs = args.inputs.resolve(strict=True)
    work = output_path(args.work)
    cmake = shutil.which("cmake")
    if args.jobs < 1 or not cmake or not shutil.which("ninja") or not shutil.which("cl"):
        parser.error("Use an x64 MSVC developer shell with CMake, Ninja and a positive --jobs value")
    header = args.skee_header.resolve(strict=True)
    if sha(header) != SKEE:
        parser.error("SKEE header differs from the pinned input")
    verified_inputs(inputs)
    work.mkdir(parents=True, exist_ok=False)
    sdk = work / "commonlib"
    shutil.copytree(inputs / "CommonLibSSE-NG-0c95630", sdk)
    shutil.copytree(inputs / "openvr", sdk / "extern/openvr", dirs_exist_ok=True)
    prefix = work / "prefix"
    for name, options in PROJECTS.items():
        build = work / name
        subprocess.run([cmake, "-G", "Ninja", "-S", str(inputs / name), "-B", str(build),
                        "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF", "-DBUILD_TESTING=OFF",
                        "-DCMAKE_POLICY_VERSION_MINIMUM=3.10", "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
                        "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL", f"-DCMAKE_PREFIX_PATH={prefix}",
                        f"-DCMAKE_INSTALL_PREFIX={prefix}", *("-D" + item for item in options)], check=True)
        subprocess.run([cmake, "--build", str(build), "--target", "install",
                        "--parallel", str(args.jobs)], check=True)
    settings = dict(cmake=cmake, generator="Ninja", prefix=str(prefix), commonlib=str(sdk),
                    skeeHeader=str(header))
    out = work / "build.local.json"
    out.write_text(json.dumps(settings, indent=2) + "\n", encoding="utf-8")
    print("Copy or merge these settings into the checkout's build.local.json:", out)


if __name__ == "__main__":
    main()
