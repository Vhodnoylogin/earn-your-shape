# OBody NG and player training in Skyrim SE

On 2026-12-28 the player kept the trained shape contribution when switching
OBody presets, reloading a save and switching back. No OBody patch was
needed. The prepared clothes changed with the body. The unmodified
miner's outfit did not respond to either mod.

## Scope and versions

- Skyrim SE 1.7.104, SKSE 2.3.1, RaceMenu NG 0.5.0.0, XPMSSE 5.06,
  unmodified OBody NG 5.2.2, SkyUI, UIExtensions, PapyrusUtil and
  SKSE Menu Framework. The OBody database exposed 15 male and 11 female presets.
  RaceMenu used `bEnableBodyMorph=1`, `bEnableBodyGen=0` and
  `iBodyMorphMode=0` in the temporary profiles.
- LP 0.3.0, commit `56dcf0b`, runtime and muscle-only selection from
  `LivingPhysique-0.3.0-SE.zip` (SHA-256
  `9f589caa7bff9fc4edaa43de4de5c9e742213dc61b7337a8c120d0028acef5c2`).
  The regional build was at `984d7ba`. Both identify as 0.3.0.
  Their DLL SHA-256 hashes start with `d4d772211ef794d3` and
  `8c6661cc5e325875`, respectively. Each used its own profiles.
  Nutrition was off. No optional LP MCM was needed.
- Managed launches via the shared Launch Queue 0.5.1, Skyrim Autotest
  0.5.1, DevBench 1.43.0 and Autotest Geometry SE 1.0.2.
  Separate temporary MO2 profiles in the shared SE test instance.
  New game through Realm, then QASmoke. Player weight 75 throughout.

| LP profile | Installed body | Preset A → B | Clothes and armor |
| --- | --- | --- | --- |
| `himbo` | HIMBO 5.8 high poly NeverNude, BnP male 2.1 | HIMBO Default → HIMBO Five | HIMBO BG-DG-DB Refits for OBody 5.8a |
| `cbbe` | CBBE 2.0.3 NeverNude | CBBE Slim → CBBE Strong | CBBE 2.0.3 |
| `3ba` | CBBE 3BA 2.48 Amazing NeverNude | CBBE Slim → CBBE Strong | 3BA Vanilla Outfits Redone, True Fluff 5.5.1 |

LP settings used the default `maleProfile` of `himbo` and `femaleProfile`
of `3ba`, except for the CBBE tests, which set `femaleProfile` to `cbbe`.
BodySlide 5.8.2 used **Build Morphs** with `HIMBO Zero for OBody` or
`- Zeroed Sliders -`. MorphBench 0.11.0 read the resulting geometry.
The tests enabled the installed body mods and the appropriate BodySlide
outputs in MO2. An independent build of each body matched its two NIFs
and TRI byte for byte. The outfits were built from the corresponding
projects for each body.

## Results

Each entry below is a separate managed run. Counts list 48 selected points
per mesh, with preset A first and B second. Each pair compares training
against the same preset without training. A point counts above 0.001
model units. The LP column counts all profile outputs that matched after
the switch, reload and return to A. The active count excludes zeros.

| LP | Body | Body A/B | Apron A/B | Iron A/B | LP matched (active) | Run |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| 0.3.0 | HIMBO | 47/47 | 46/46 | 46/46 | 20/20 (13) | `20261228-181553-ff8c29` |
| 0.3.0 | CBBE | 48/48 | 48/48 | 48/48 | 20/20 (12) | `20261228-182632-239ba7` |
| 0.3.0 | 3BA | 48/48 | 45/45 | 48/48 | 20/20 (13) | `20261228-183420-37f7f0` |
| 984d7ba | HIMBO | 48/48 | 46/46 | 47/47 | 21/21 (14) | `20261228-175910-b4a092` |
| 984d7ba | CBBE | 48/48 | 48/48 | 48/48 | 20/20 (12) | `20261228-174609-fe4ec9` |
| 984d7ba | 3BA | 48/48 | 45/45 | 48/48 | 20/20 (13) | `20261228-173612-7de44f` |

The arm slider below is a direct read of the distinct RaceMenu keys on
the same player. The LP value is constant across A and B, including the
first query after reassignment. The last three columns give maximum
sampled training displacement on A in model units. On CBBE and 3BA,
a negative `Arms` value adds upper-arm volume. The slider is inverted.

| LP | Profile | Slider | OBody A → B | LP after | Body | Apron | Iron |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 0.3.0 | HIMBO | ArmsFore | 0.75 → 0.87 | 0.926578 | 4.2821 | 4.4146 | 4.3969 |
| 0.3.0 | CBBE | Arms | 0.5625 → 0.125 | -1.203057 | 1.5708 | 1.4997 | 1.2488 |
| 0.3.0 | 3BA | Arms | 0.5625 → 0.125 | -1.203648 | 1.5714 | 1.4950 | 1.3653 |
| 984d7ba | HIMBO | ArmsFore | 0.75 → 0.87 | 0.871559 | 4.2807 | 4.4131 | 4.3954 |
| 984d7ba | CBBE | Arms | 0.5625 → 0.125 | -1.203291 | 1.5711 | 1.5000 | 1.2490 |
| 984d7ba | 3BA | Arms | 0.5625 → 0.125 | -1.202221 | 1.5695 | 1.4932 | 1.3636 |

After training, switching A → B moved all 48 samples on each body and
cuirass. On the aprons it moved 48 for HIMBO and CBBE and 45 for 3BA.
The six main conditions had risen from zero to values between 0.819570
and 0.834118. Within each run they remained unchanged through the switch,
save/load and return. The four probed sliders had zero `OClothe` contribution.

The largest error against TRI prediction was 0.0000223 across all
36 same-preset comparisons. After loading at B the body returned
the same sampled coordinates. After switching back to A the body and
both refits returned the same trained coordinates as before switching.

The miner control did not move at any measured point after training
or preset reassignment. The released build tested it on all three bodies,
the preview on HIMBO and CBBE. The preview CBBE control measured training
on A and reassignment to B, without a second untrained control at B.
The preview 3BA comparison covered the body and the two refits only.

The game exited normally with code 0 in each of the six comparisons.
All notices closed, restoration reported no errors and the original
save inventories matched. No test profile or mod is needed for play.

## Method

1. Verify LP tracking, nutrition mode, actor sex and a zero arm condition.
   Set preset B using OBody's actual `OBodyNative.AssignPresetToActor`
   with immediate application. Read back `GetPresetAssignedToActor`.
   Test without a torso item (NeverNude), with Blacksmith's Apron
   (`0005B69F`) and Iron Armor (`00012E49`). Check the worn form and the
   live actor's geometry inventory. Repeat with A in reverse order.
2. While on A, advance the game calendar between workouts and submit
   `LivingPhysique.SubmitActivity("swim", 600.0)` once per day for 15 days.
   Check all 15 returns. Read the six main conditions exposed by Papyrus,
   four sliders by owner (`LivingPhysique.Morphs`, `OBody`, `OClothe`)
   on the body and the two refits and **every** LP output on the body.
3. Assign B while the cuirass is still equipped. Probe an LP arm key on
   the next call and examine the cuirass before re-equipping anything.
   Repeat the three measurements at B. Make and reload a disposable save
   at B without a torso item, check the body again, switch back to A
   and verify the body, apron and cuirass. Match regions and keys to
   within 0.000001. Morph channels include values that stayed zero.
4. For each mesh select 48 vertex indices from the pinned VFS winners,
   including strong offsets on both sides and distributed samples.
   Read CPU coordinates before applying the pose. Require consistent
   frame windows and stable topology. At each preset separately, compare
   the in-game displacement against the sum of the installed TRI offsets
   multiplied by the measured LP output for each channel. Require a
   nonzero training effect, maximum residual below 0.001 model units,
   actual preset movement and recovery of the trained shape. The counts
   measure these samples only. Different LP profiles can select different
   indices, so compare a given mesh within a run. Counts do not quantify
   visible growth or volume.
5. Where listed, equip the untouched Skyrim miner's clothes (`00080697`).
   Its original meshes have no BODYTRI link. Compare 48 fixed samples
   before and after training on A and after the switch to B. Verify that
   LP and OBody still contribute to the actor while wearing the item.

WGC captures use the game client at 1692 × 2115 with the HUD hidden and a
matched camera around each capture. Small changes in idle pose and lighting
are possible. The checks do not establish final skinned vertex positions,
collision-free motion, automated activity detection, OBody's menu,
NPC distribution, physics, arbitrary presets, other outfits or VR.

## Repeating the comparison

Use the same test-only helpers as the [release checks](0.3.0.md). Compile
`LPReleaseClock.psc`, `LPReleaseRead.psc` and `LPOBodyRead.psc` from
[the test sources](../papyrus) against the LP script, the test NiOverride
interface, the matching SKSE sources (including Actor.GetWornForm) and
Bethesda's scripts. Put only the resulting three PEX files into a separate
test mod. Never package them in the FOMOD. Build
[CaptureClient.cpp](../cpp/capture/CaptureClient.cpp) on Windows with
MSVC C++20, Windows SDK, d3d11, dwmapi, user32 and windowsapp for WGC images.
The numerical comparison also works without WGC using `--numbers-only`.
For the offline checks run the following in the repository.

```powershell
python -B -m unittest discover -s development/src/test/python -p test_obody.py
```

For each body use a separate temporary profile named `Living Physique ...`
in the shared SE test instance. Work on MO2 only during a granted external
turn, then restore the original selection and close that ticket. Never put a
managed run inside a manual reservation. A managed run owns its own
queue notice. Keep the game closed otherwise. Use the installed Autotest
`connect --edition se --mode script --profile <profile> --directory <trial>
--runtime <runtime>` with a private trial directory and runtime under the
workspace. Keep credentials, files from other mods, saves, logs and dumps
outside the repository.

Provide `profile.txt` with the exact name and a fresh `config.json` in an
alphanumeric trial directory. Set `required_mods` to include the actual
dependencies. Pin VFS winners and SHA-256 for the game DLLs, settings,
profile JSON, PEX, skeleton, body, preset XML and both pieces of gear.
Include each matching `_0.nif`, `_1.nif` and `.tri` as explicit entries.
Use Autotest Geometry SE 1.0.2 with its installed manifest, the standard
DevBench config and main-menu-v1 shutdown. Prepare and validate before
running. This reads the actual local BodySlide files through MorphBench,
without copying models to test data.

```powershell
# Run from the LP repository with private paths supplied by the operator.
$tests = 'development/src/test/release'
$py = Join-Path $mb 'launcher/python/python.exe'
& $py -B "$tests/check_obody.py" prepare $family $trial --host $mb --scratch $scratch --vanilla-control
if ($LASTEXITCODE) { throw 'Review inputs and VFS winners' }
& $tool --config "$trial/config.json" config-check --scenario "$trial/scenario.json"
if ($LASTEXITCODE) { throw 'Review scenario and config' }
New-Item -ItemType Directory -Path "$trial/shots" -ErrorAction Stop
python -B "$tests/capture.py" $trial $tool $camera
if ($LASTEXITCODE) { throw 'Check result, restoration and closed notice' }
& $py -B "$tests/check_obody.py" check $family $trial --host $mb --scratch $scratch
```

Use uppercase `HIMBO`, `CBBE` or `3BA`. For a short calibration use
`smoke` instead of `prepare` and inspect the observations directly. It
uses a disposable save/load to initialize LP after direct entry to QASmoke.
The complete run starts through New Game with the correct sex already set.
Use a disposable male Nord for HIMBO and a female Nord for CBBE and 3BA.
For the latter, a local appearance-only Player record (NPC_ 00000007)
after Realm used its winning nonappearance fields, set the female flag
and weight 75 and used Skyrim's NordFemalePreset01 head parts and tints.
This test setup is not a requirement for players. No test ESP, body files
or third-party assets are distributed. Never run this scenario on an
existing character. A runtime sex change left the previous head attached
in a pilot, so those pictures were discarded. The checker now verifies
the head, tint count, sex, weight and equipped model at runtime.

The example includes unchanged miner's clothes from Skyrim. Remove
`--vanilla-control` if the profile has replaced those meshes. The two main
outfits are mandatory. When collecting numbers only, add `--numbers-only`
to preparation and use the managed command below in place of `capture.py`.

```powershell
$profileName = (Get-Content -Raw -LiteralPath "$trial/profile.txt").Trim()
& $tool --config "$trial/config.json" run --json --requester "Living Physique" `
    --profile $profileName --scenario "$trial/scenario.json" --launch-attempts 1 > "$trial/managed.json"
```

Use the same final `check` command after successful restoration.

Retain the measurements and selected original pictures only after checking
that the managed session was restored, its queue notice closed and the
original saves unchanged. Remove trial outputs and remove the temporary
profile and mods during a fresh external turn.
