# Earn Your Shape test scenes

Use one scene ZIP per trial. Each ZIP has an installable data root and all
the EYS test helpers that trial calls. Several scenarios share the same
scene. The scenario JSON stays with the runner. No scene requires another
test ZIP. Keep these private archives out of the player installer.

| ZIP | When to use it | Contents |
| --- | --- | --- |
| `test_EYS_Observation.zip` | SE movement, startup, scope, travel, modes 0 and 2 without the outdoor prompt, BHUNP training, character or calibration photos, VR gameplay and menus | LPReleaseRead |
| `test_EYS_Calendar.zip` | Standalone nutrition, BHUNP diet, training and food photos | LPReleaseRead, LPReleaseClock |
| `test_EYS_Survival.zip` | Official Survival Mode with outdoor activation and prompt verification | LPReleaseRead, LPReleaseSurvival |
| `test_EYS_SurvivalImproved.zip` | Survival Mode Improved meal and calendar scenario | LPReleaseRead, LPReleaseClock, LPReleaseSurvival |
| `test_EYS_OBody.zip` | Short and full OBody comparisons | LPReleaseRead, LPReleaseClock, LPOBodyRead |
| `test_EYS_ActorIntegration.zip` | [Startup quest and two stationary actors](../fixtures/actor-integration/README.md) | LPActorIntegrationQuest, test_LivingPhysiqueActorIntegration.esp |

Script names in the table correspond to `Scripts/<name>.pex`. Only the
last archive adds an ESP. The clock temporarily changes the time scale in
QASmoke. The Survival probe only reads the official globals. The quest
submits one explicit smithing action to the trained NPC.

## Build outside the game

Use Python 3.12, Caprica 0.3.0 and the SDK imports including SKSE's
`Actor.GetWornForm`. Run these PowerShell examples at the repository root.
`$tools` points to the shared tools directory. Use a fresh output path with a
short parent path for the nested Spriggit cache.

```powershell
$workspace = 'D:\Skyrim Modding'
$tools = Join-Path $workspace 'Tools'
$scenes = 'development/earn-your-shape/src/test/scenes'
$papyrus = @('--compiler', "$tools\Caprica\Caprica.exe", '--imports', "$tools\CLAW\sdk\compiler-imports")
python -B "$scenes/scene_catalog.py" $scenario
python -B "$scenes/build_scenes.py" @papyrus --scene Observation --out "$workspace\Builds\EYS-Observation"
```

The first command selects an archive from an existing release scenario
JSON path in `$scenario`. It rejects unknown helper combinations. Building
a single script-only scene needs neither a scenario nor a CLAW checkout.
Repeat `--scene` to select a subset. Omitting it builds all six.

The quest build additionally uses Git, Spriggit and the local 0.41.0
Skyrim YAML translator cache including `.store`. It reads the
[pinned CLAW source tree](https://github.com/Vhodnoylogin/claw/tree/c160832a145ebfefc54e75924a9ed03167a84547/development/claw/test/resources/plugins/test_CLAWLPRegression)
directly from Git. It never checks out a branch or accesses a live game
master. The temporary template ESP stays in the build directory and is
discarded with the other intermediates.

```powershell
$cache = "$tools\CLAW\spriggit-0.41\Spriggit\Translations\Spriggit.Yaml.Skyrim\0.41.0"
$actors = @('--claw', "$workspace\Repositories\claw", '--spriggit', (Get-Command spriggit.exe).Source, '--translation-cache', $cache)
python -B "$scenes/build_scenes.py" @papyrus @actors --out "$workspace\Builds\Earn-Your-Shape-Test-Scenes"
```

The builder normalizes private PEX header fields, checks each scene's
allowed file list and reads every ZIP back. For the quest it also checks
the Form 44 header, sole master `Skyrim.esm`, actor positions and enabled
flags, quest properties and a second Spriggit round trip. `scenes.json`
records the inputs, member hashes, ZIP hashes and quest identities.
`SHA256SUMS.txt` covers the archives and report. Only the ZIPs are installable.

## Separate scene and product inputs

The [older disabled-actor plans](../fixtures/live-acceptance/README.md) use
the standalone `test_CLAWLPRegression.esp` scene from CLAW. They use no EYS
helper archive. Its references start disabled. The EYS startup quest owns
new, initially enabled references with the same local numbers in a different
plugin. Resolve full IDs from the active load order for each trial.

Always install EYS, SKSE, RaceMenu, required bodies and any scenario-specific
dependencies from their own archives. Keep BodySlide output separate.
`LivingPhysique.psc`, SDK scripts, Debug and NiOverride declarations are
compile-time inputs only. No scene supplies runtime APIs, settings, body
profiles, meshes, saves or fixes. Keep diagnostic overrides outside the
scene and exclude such runs from release qualification.

Use a disposable profile and the shared launch queue for any future live
check. Record actual ZIP hashes, versions, FOMOD choices, file providers,
plugin order and deviations. Check restoration before discarding run data.
The [0.4.0 measurements](../release/0.4.0.md) refer to the original test
scripts. The rebuilt archives have separate offline evidence.

## Offline regression checks

```powershell
python -B -m unittest discover -s "$scenes/../python" -p test_scene_archives.py
python -B "$scenes/../fixtures/actor-integration/test_readback.py"
```

The first suite generates SE and VR plans in memory and compares calls with
the test declarations. Its diagnostic report check uses the offline native
workbench CLI supplied by `run_suite.py` or `LP_SCENE_NATIVE`.
