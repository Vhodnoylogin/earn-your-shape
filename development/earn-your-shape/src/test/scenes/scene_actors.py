"""Build the active EYS pair from pinned source, without installing CLAW or reading game data."""
from __future__ import annotations

import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
from zipfile import ZipFile

FIXTURE = Path(__file__).resolve().parents[1] / "fixtures/actor-integration"
COMMIT = "c160832a145ebfefc54e75924a9ed03167a84547"
RESOURCE = "development/claw/test/resources/plugins/test_CLAWLPRegression"
TREE = "75500d1ca7717804344ca4dc59785e74d55dae61"
TRANSLATOR = "a7b4d65e0916e0f11d1530458e7e973d9bb4df887b486177275185199c9532f8"

# Keep the fixture reader independent of the product's tools/build.py.
spec = importlib.util.spec_from_file_location("eys_actor_fixture", FIXTURE / "build.py")
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)
RECIPE = json.loads((FIXTURE / "recipe.json").read_bytes())
PLUGIN = "test_LivingPhysiqueActorIntegration.esp"
SCRIPT = "LPActorIntegrationQuest"


def verify(data: bytes) -> dict:
    if (RECIPE["plugin"] != PLUGIN or RECIPE["script"] != SCRIPT or
            RECIPE["masters"] != ["Skyrim.esm"] or len(RECIPE["actors"]) != 2):
        raise ValueError("Unexpected EYS actor scene recipe")
    facts = fixture.verify_plugin(data, RECIPE)
    if b"test_claw" in data.lower() or b"clawprobe" in data.lower():
        raise ValueError("Shared template identity leaked into the EYS scene")
    return facts


def shared_source(claw: Path, destination: Path):
    """Read only the immutable source tree, even if the other checkout has pending edits."""
    def git(*args):
        return subprocess.check_output(
            ["git", "-C", claw, *args], env=dict(os.environ, GIT_NO_LAZY_FETCH="1"), timeout=30)

    if git("rev-parse", f"{COMMIT}:{RESOURCE}").decode().strip() != TREE:
        raise ValueError("Wrong CLAW actor source tree")
    with ZipFile(io.BytesIO(git("archive", "--format=zip", TREE))) as archive:
        archive.extractall(destination)


def build(work: Path, run, *, claw: Path, spriggit: Path, cache: Path) -> tuple[bytes, dict]:
    translator = cache / "Spriggit.Yaml.Skyrim.exe"
    if fixture.digest(translator.read_bytes()) != TRANSLATOR or not (cache / ".store").is_dir():
        raise ValueError("Expected the Spriggit.Yaml.Skyrim 0.41.0 cache including .store")
    shutil.copytree(cache, work / "Spriggit/Translations/Spriggit.Yaml.Skyrim/0.41.0")
    source = work / "template"
    shared_source(claw, source)
    template = work / "test_CLAWLPRegression.esp"
    run([spriggit, "deserialize", "-i", source, "-o", template, "-t", "1"], "template-build")
    # Use the NPC and cell only. The disabled CLAW references are unsuitable
    # for the EYS startup quest, which waits for both actors to have loaded 3D.
    seed = fixture.build_seed(template.read_bytes(), RECIPE, actor_template={
        "type": "NPC_", "formId": "01000800", "editorId": "CLAWProbeTrained"})
    fixture.build_plugin(seed, RECIPE, work, work, spriggit, run)
    data = (work / PLUGIN).read_bytes()
    return data, {
        "claw": {"commit": COMMIT, "path": RESOURCE, "tree": TREE},
        "spriggitSha256": fixture.digest(spriggit.read_bytes()),
        "translatorSha256": TRANSLATOR,
        "recipeSha256": fixture.digest((FIXTURE / "recipe.json").read_bytes()),
        "wiring": verify(data),
    }
