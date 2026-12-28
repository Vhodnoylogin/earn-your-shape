# Regional preview checks

The [player guide](../../../docs/regional-muscles.ru.md) describes the install,
save compatibility and wardrobe selection. These checks cover an offline SE
preview. They do not certify an in-game preset, armor combination or pose.

## Reproduce the preview or check a different wardrobe

Use the [native build instructions](../../../docs/build.md) and the
[editor setup](../../../morphbench-plugin/src/main/docs/build.md). The shared
CLAW Projection dependency is resolved by both from the same checkout.
Reproducing the reviewed preview needs no models, MorphBench or NumPy.
Only the wardrobe check uses `$mb` (installed MorphBench 0.11.0 root) and
`$plan` (your private list of inputs). Use a fresh working folder and an x64 MSVC shell. Run from the repository root.
Build the regular native targets and MCM first. Skip the first two commands
if they are already built and verified.

```powershell
python -B development/tools/build.py all --source-sdk --offline --reproducible --jobs 1 --build-dir target/native
python -B development/tools/build.py mcm --build-dir target/native
$native = (Resolve-Path target/native).Path
$cli = Join-Path $native 'living-physique-workbench-cli.exe'
$inspector = Join-Path $native 'living-physique-cosave-inspect.exe'
$stage = (New-Item -ItemType Directory -Path target/regional-check).FullName
$overlay = Join-Path $stage 'overlay'
$plugin = Join-Path $stage 'editor'
$game = Join-Path $stage 'LivingPhysique-Regional-Preview-SE.zip'
$tools = Join-Path $stage 'LivingPhysique-Regional-Tools.zip'

python -B development/tools/regional/preview.py --output $overlay
python -B development/morphbench-plugin/build.py --offline --output-dir $plugin --regional-overlay $overlay
python -B development/tools/package.py --build-dir $native --mcm-dir "$native/mcm" --regional-overlay $overlay --output $game
python -B development/tools/package_regional.py --native $cli --output $tools
```

The [reviewed selection](../../../tools/regional/preview.py) rebuilds LP-only
JSON from the base profiles, explicit channel choices and the measured SHA-256
values. For a new wardrobe replace just the `preview.py` invocation with

```powershell
$py = Join-Path $mb 'launcher/python/python.exe'
& $py -B -X utf8 development/src/test/regional/test_regional.py
& $py -B -X utf8 development/tools/regional/build.py --host $mb --scratch $stage --plan $plan --flexion --native $cli --output $overlay --summary
```

The builder accepts a subset of supported families for local use. The following
checks expect all three with the tested limb channels.
Use Node.js for the editor tests. Run Python with assertions enabled.

```powershell
node development/morphbench-plugin/src/test/node/regional-editor.cjs $plugin
python -B development/src/test/regional/check_packages.py --installer $game --editor $plugin --native $cli --inspector $inspector
python -B development/src/test/regional/check_training.py --installer $game --native $cli --editor $plugin
```

Use `--editor $plugin` on a second wardrobe check with a new output folder
to compare each sampled projection to the embedded WASM. The extracted toolkit
accepts `-Editor $plugin -Flexion`. Compare the resulting LP JSON byte for byte.
The optional inspector builds a synthetic SKSE container around native states.
It checks the six parent records, six muscle records, checksums, paired inbox,
record versions and exact readback without touching a game save.

For the browser use [an isolated host](../../../morphbench-plugin/src/test/README.md)
and `run.cjs --regional required --studio required --snapshots required --screenshots off` in
addition to the usual URL, model map, archive and output arguments. The
`matrix-time-ui.cjs` runner accepts that same model map and screenshot switch.
Run the general `offline.cjs` suite on a separate standard editor build without
the overlay. It tests migration from the 192-byte format as well as opt-in
regions. Keep machine-specific paths, bodies and reports out of Git.

## Local results, 28 December 2026

### Paired training and queue in MorphBench 0.11.1

The [training comparison](../../../morphbench-plugin/src/main/docs/workbench.md#compare-training-programs)
now runs inside the editor. The independent [native reference](check_training.py)
read the packaged profiles and the native workbench CLI. For 3 families × 4
workouts × 43 selectable days, every selected morph matched the built WASM
study exactly. The tolerance on each condition was 2 × 10⁻¹². Copying a program
to the queue reproduced the final morphs for days 0, 1, 14, 21, 22 and 42
across all twelve series with nutrition off.

In the installed local preview the browser opened two handles for the same
NeverNude resource on each of four profiles. On day 14 of archery, the summed
counts of changed vertices across the right preview's shapes were 11,752
for HIMBO, 14,593 for CBBE, 19,433 for 3BA and 28,407 for BHUNP. These counts
depend on topology. They do not rank visual strength. The BHUNP mapping still
uses parent regions. The left morph map stayed empty. The selected right map
matched the exported result before and after tab changes and report reloads.
The host's main model and morphs were unchanged after closing both previews.

The [browser checks](../../../morphbench-plugin/src/test/browser/studio.cjs)
covered forward and reverse camera input, including an oblique view. The two
views matched in world scale, with pan rounded to the SDK's nearest float32.
The two tabs fit panel widths of 890 and 453 pixels without horizontal page
overflow. No Skyrim process or mod manager was involved.

The regional ZIP passed the separate 10 matrix/time, 4 mixed-queue and 17
editor checks. The standard catalog also passed the paired browser suite
on all four families. Its first attempt stopped on a local Chromium
`ERR_NO_BUFFER_SPACE` for the host registry. A new browser profile completed
the same checks with the unchanged ZIP. The standard offline suite made
1,270 requests per engine with zero maximum difference. The camera test
also checks stale events, SDK echoes and a pending gesture during close.

### Optional vanilla Batch Build filters

The preview FOMOD includes [one original group file](../../main/resources/bodyslide/LivingPhysique-Vanilla.xml)
referencing separately installed projects by name. The [player guide](../../../docs/regional-muscles.ru.md#ванильная-одежда)
lists the exact refit versions. Each of the three groups covers the same six
torso outfits, their first-person equivalents and selected footwear and gloves.
The two female groups target overlapping paths. Build only one in a given output.

An isolated offline BodySlide 5.8.2 build used the original outfit projects,
their reference data and the body authors' presets. Run once per group with
the [BodySlide batch arguments](https://github.com/ousnius/BodySlide-and-Outfit-Studio/wiki/Command%E2%80%90line-arguments)
`--groupbuild "<group>" --preset "<preset>" --trimorphs --targetdir "<fresh folder>"`.

| Group | Preset | Projects | NIFs | TRI files |
| --- | --- | ---: | ---: | ---: |
| LP Vanilla - HIMBO | HIMBO Zero for OBody | 18 | 36 | 18 |
| LP Vanilla - CBBE | - Zeroed Sliders - | 17 | 34 | 17 |
| LP Vanilla - 3BA | - Zeroed Sliders - | 18 | 36 | 18 |

All 53 project names resolved once in the corresponding OSPs, without duplicate
outputs inside a group. All builds exited successfully. The [reader](../../../tools/regional/meshes.py)
validated both weights, BODYTRI bindings, topology and TRIP indices for all 53.
The 3BA blacksmith torso lacked an effective `CalfSize` displacement in this build.
Build Morphs does not guarantee coverage of every LP control. This test did not
measure clearance, launch OBody or run the game. It is separate from the 49-pair
calibration below.

### Inputs

The native source pin in the paired editor is `2b796fe`. The shared projection
comes from CLAW `c05ab71`. The browser and the toolkit used MorphBench 0.11.0.
All real meshes stayed outside Git and the three ZIPs. The reference bodies
were NeverNude BodySlide outputs with matching TRIP, plus one first-person
body for each family. The test read the installed bodies in place. For
clothing it used selected files from the following local packages.

* HIMBO V5 BG/DG/DB Refits for OBody 5.8a supplied 18 pairs. CBBE 2.0.3
  Curvy with the matching morph files supplied 17. Each set covered Miner,
  Blacksmith, Farm Clothes 01, Mage Apprentice, Iron Heavy and Iron Light,
  their six first-person counterparts, Iron boots and gauntlets, and footwear
  for Farm, Blacksmith and Apprentice. HIMBO also included Miner boots.
* KSO Mage Robes for Females 1.10.2 provided 14 3BA pairs. These covered
  Archmage, two Apprentice, two Journeyman and two Vagrant variants and their
  first-person equivalents.
* Separate negative controls used Knight-Errant with ambiguous BODYTRI and
  Hinterland Ranger with incompatible skin placement. Both failed before
  export. This says nothing about how the game itself handles those mods.

### Fitting and limitations

The contact screen uses weights 0, 50 and 100. It considers vertices where
the body slider moves at least 0.01 NIF units and at least 25% of its peak.
Within 1.5 units the clothing needs at least 60% agreement, a length ratio
of 0.1 to 3 and direction cosine above 0.2. Close layers can veto a change.
Embedded skin alone cannot qualify a garment. Shared bone frames place
each shape relative to the reference body at both endpoint weights.
Two HIMBO first-person shapes needed a rigid transform. Checking raw
sleeve coordinates had incorrectly associated them with the calves.

For each family, `trajectories.py` samples 67 reachable states from ten
exercise histories, rest, mixed exercise and three nutrition histories.
Stock and proposed morphs are compared at exactly the same state. Each
of 55 weight pairs (126 shapes) is checked at three static weights and five
synthetic high-weight bends. These use each shape's own skin influences,
elbows at 30, 45, 60, 75 and 90 degrees, with knees at −40 degrees.
These are geometric stress cases, independent of animation or physics.

A face reversal is a nonpositive dot product with the reference normal.
On paired skin and fabric, the test follows fixed rest-normal rays to the
same triangles. Only hits valid in both samples count. A new crossing
requires an initial clearance of at least 0.02 units and a final penetration
of at least 0.02. Neither measure covers every kind of clipping, especially
near cutouts or where the original outfit omits the underlying skin.

| Final samples | Paired gap comparisons | Stock reversals | Reversals avoided | Stock negative gaps | New reversals | New crossings |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Static | 19,329,455 | 18,386 | 54 | 16,631 | 0 | 0 |
| Synthetic bends | 32,162,501 | 33,962 | 666 | 31,426 | 0 | 0 |

Counts are repeated observations, not distinct defects. Rejected attempts
are excluded. In 42 of the 49 pairs a garment shape had an observed peak
change above 0.00001 units relative to the stock morphs (16 HIMBO, 12 CBBE,
14 3BA). The other seven pieces did not exceed that threshold. The full 3BA
candidate introduced one reversal on the embedded
skin in a first-person Journeyman sleeve at 60 degrees under day 7 Survival.
After dropping the extra shoulder channel and reducing the `Arms` and
`MuscleArms` accents to one quarter, the angle was 89.44 degrees, versus
89.07 for stock and 91.56 with the full arm accents. Reducing `ForearmSize`
as well made the angle worse (89.63). The guard excludes counteracting
sliders from a veto and rechecks the whole wardrobe after every edit.

### Matched training in Chromium

The integration ran the packaged plugin inside the actual sandboxed iframe,
with SDK v1 snapshots, on installed HIMBO, CBBE, 3BA and BHUNP. All four
passed 30 days of swimming, 60 days of rest, exact state reload, paired
geometry checks and preview cleanup. BHUNP retained its original morph
outputs. The shared settings can still activate muscle tracking for that actor.
The matching 12-column UI passed ten checks including manual override and
automatic inheritance. A separate stock build passed the same four bodies
and nine applicable UI checks with six columns and 192-byte states.

For each pair below the full UI simulation and a detached WASM request used
14 days of training. In the detached request only the parent load was retained.
The test required all corresponding limb conditions to match the UI values,
and the two parent scores to match each other. Only the named limb channels
were sent to a disposable host preview. The table counts body vertices moving
by more than 0.00001 NIF units **between** the two exercise choices.
The comparison page displays normal full workouts with all loads active.

| Body | 48 shots vs 70 blocks per day | Peak difference | 700 s walking vs 250 s sneaking per day | Peak difference |
| --- | ---: | ---: | ---: | ---: |
| HIMBO | 2,172 | 0.21630 | 1,446 | 0.18648 |
| CBBE | 2,618 | 0.02557 | 1,333 | 0.05630 |
| 3BA | 3,518 | 0.02858 | 2,266 | 0.08313 |

Vertex counts depend on topology. The measured peak arm effect is smaller
on CBBE and 3BA. CBBE `CalfSize` was identical between workloads in this
wardrobe, with the remaining difference coming from `MuscleButt`.
No visual quality claim follows from a nonzero numerical difference.

### Regression and packaging

* 20 CTest targets and 25 synthetic wardrobe and preset tests passed. The extended
  Python run with the native CLI, inspector, MCM and FOMOD enabled ran 347
  tests, including 43 skipped cases requiring additional fixtures or tools.
* The regular editor had 1,270 paired requests and 191,493 assertions with
  zero measured difference. The regional installer and editor had 549 pairs
  across three modes and three profiles. All final morphs and nutrition
  results matched exactly. In 30 activity steps the binary states differed
  in low bits. Maximum condition error was 2.23 × 10⁻¹⁶ or less. Cross-reading
  the opposite engine's state preserved all bytes.
* The inspector read 36 synthetic regional saves. It rejected a corrupt LPST,
  a missing inbox and an incorrect LPDF version. The original HTML prototype passed all
  258 combinations of body, limb group and day plus the day shortcuts.
* Offline FOMOD planning through MO2 API Bridge accepted six valid options
  and rejected 26 invalid selections. The optional MCM contains the unchanged
  LP 0.3.0 ESP and PEX files. Recompiled script listings matched both sets
  of functions. No live game, mod manager or profile was used for these checks.
* Repeated runs of the packaged wardrobe toolkit gave byte-identical
  profiles. The installer and editor shared those exact LP definitions.
  Packaging reconstructs approved rows from stock LP data before admitting
  them. No local path, vertex, triangle, body, texture or wardrobe plan is
  an input to the packaged runtime profiles.

### Repeating the native link

The first clean parallel MSVC 19.51 build in a separate source path passed
the test suite but differed in one section of generated code inside the
standard library's `_Write_escaped` in `Plugin.cpp.obj`. Relinking the same
objects preserved each binary. Recompiling that translation unit with a
single build job reproduced the original DLL three consecutive times.
Keep the [reference build](../../../docs/build.md) serial. The triggering
compiler condition remains unknown. This observation does not establish
bitwise reproducibility across arbitrary builds.
