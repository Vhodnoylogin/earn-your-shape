# BodySlide build check

## 0.4.0 detail and depletion profiles

On 2026-12-29 BodySlide 6.2.0 built 42 NeverNude variants, 14 per
family. At each of the two weight endpoints every one of the ten new
controls moved body vertices. The neutral NIFs were byte-identical to
the original zero builds. Each new TRI retained all stock names, changed
eight stock fields and added ten independent controls.

| Project | Body vertices | Original → EYS TRIP controls | Stock preset | Moved at weight 0 / 100 | Max component error |
|---|---:|---:|---|---:|---:|
| HIMBO 5.8 HP | 11,712 | 124 → 134 | HIMBO Five | 5,512 / 3,692 | 0.000114 |
| CBBE 2.0.3 | 13,554 | 121 → 131 | CBBE Strong | 1,791 / 1,410 | 0.000112 |
| 3BA 2.48 | 16,277 | 132 → 142 | CBBE Strong | 1,800 / 1,422 | 0.000114 |

These are local BodySlide measurements. They cover body projects with
integral underwear. The run did not modify external outfits or test new
TRI files in RaceMenu or OBody.

### Minimum muscle and energy reserve

The second tuning pass uses the same reference meshes. The table gives
mean left and right forearm circumferences in model units at 25%, 50%
and 75% of the reference axis from wrist to elbow. Both sources are at
−1. The three sections must increase towards the elbow on each arm.

| EYS project | Actor weight 0 | Actor weight 100 |
|---|---|---|
| HIMBO | 13.728 / 14.873 / 17.033 | 16.598 / 17.041 / 17.170 |
| CBBE | 13.165 / 14.155 / 14.806 | 13.556 / 14.164 / 14.806 |
| 3BA | 13.165 / 14.159 / 14.809 | 13.556 / 14.168 / 14.809 |

The [minimum check](minimum.py) evaluates the six-region profiles in
the native CLI and the extracted editor. Prolonged inactivity without
food must reach the same endpoint as setting the seven inputs to −1.
It also isolates detraining and low reserves. All 128 signed corners
and both isolated cases kept positive projected triangle area on the
tested body and integral underwear shapes. This samples the static
profiles at two weights. It cannot rule out clipping, different
presets, texture detail or animation artefacts.

## Earlier six-control prototype

On 2026-12-29, BodySlide 5.8.2 built the original and EYS NeverNude
projects for [these three families](../../../docs/bodyslide.ru.md). The
six new controls each produced a different body at both weight endpoints.
This check ends at the NIF and TRI files. It includes no new Skyrim,
RaceMenu, OBody or external outfit run.

| Project | Body vertices | Original → EYS TRIP controls | Old preset | Moved at weight 0 / 100 | Max component error |
|---|---:|---:|---|---:|---:|
| HIMBO 5.8 HP | 11,712 | 124 → 130 | HIMBO Five | 5,334 / 3,632 | 0.000107 |
| CBBE 2.0.3 | 13,554 | 121 → 127 | CBBE Strong | 1,791 / 1,410 | 0.000105 |
| 3BA 2.48 | 16,277 | 132 → 138 | CBBE Strong | 1,800 / 1,422 | 0.000107 |

Each row compares the same supplied preset on the two projects. The count
is the number of body vertices displaced more than 0.001 model units.
The sets retained all stock names and changed seven fields per family.
The original zero builds matched the installed NIF pairs and TRI exactly.
The EYS zero builds retained both NIFs byte for byte, with new TRI files.
The 3BA body has 18,436 pre-zap vertices. BodySlide remapped the fields
to the final 16,277 when it built the project.

Repeating the same 30 builds with BodySlide 6.2.0 (Nexus file 842905,
archive SHA-256 `f3c1ab6a6dd9d544bb0dfdc12f62cd5c89ffaf8994849ba6fd3a2a0fd994032d`)
and `--quiet` on 2026-12-29 reproduced all counts and error bounds in the
table and all 36 independent slider checks. Use 6.2.0 for subsequent checks.
These are sibling projects. The run did not enable add-on auto-conform.

## Reproduce

Use a disposable BodySlide project directory with the original mod inputs,
the EYS project files, the original CBBE.xml and HIMBO.xml presets, and
an empty output directory. Keep the following test-only presets out of
the game and the user's OBody catalogue. Use MorphBench 0.11.0's portable
Python for both scripts. Set `$bs` to that disposable BodySlide directory,
`$results` to the empty output, and `$mb` to the MorphBench installation.

```powershell
$test = 'development/earn-your-shape/src/test/bodyslide'
$python = Join-Path $mb 'launcher/python/python.exe'
& $python -B "$test/test_contours.py"
if ($LASTEXITCODE) { throw 'Synthetic mask or profile tests failed' }
& $python -B "$test/probes.py" $bs
if ($LASTEXITCODE) { throw 'Test project setup failed' }
```

For each family f in himbo, cbbe and 3ba, run the following builds
from the disposable BodySlide directory. Each command must finish before
the next. Use `BodySlide.exe --quiet --groupbuild "<group>" --preset "<preset>" --trimorphs --targetdir "<results>/<label>-<f>"`.
Use fresh destinations. The group for the original project is
`EYS Source <f>` and the variant group is `EYS HIMBO`, `EYS CBBE` or `EYS 3BA`.

| Label | Group | Preset |
|---|---|---|
| original-zero | Original | HIMBO Zero for OBody or - Zeroed Sliders - |
| variant-zero | Variant | Same zero preset |
| original-preset | Original | Old preset from the table above |
| variant-preset | Variant | Same old preset |
| Individual EYS slider name, once for each of the ten | Variant | `Probe <f> <slider name>` |

```powershell
& $python -B "$test/check.py" --host $mb --body-slide $bs --results $results
if ($LASTEXITCODE) { throw 'BodySlide comparison failed' }
# Set $native to the workbench CLI and $editor to the unpacked plugin directory.
& $python -B "$test/minimum.py" --host $mb --results $results --native $native --editor $editor
if ($LASTEXITCODE) { throw 'Minimum projection or geometry check failed' }
```

The checker reads both BODYTRI references and compares actual vertices
and topology. For the existing preset, compare its NIF difference to
the sum of the changed TRI fields weighted by the preset XML.
For each independent control compare the NIF displacement from neutral
to the new TRI field at 45% and 100%. All 60 individual checks showed
nonzero motion. For each EYS family the TRI stayed byte-identical across
all twelve variant presets. The tolerance accounts for TRIP quantization.

These numbers test the propagation of slider changes. They do not
evaluate the appearance of every possible combination of presets.
