# Verification inputs

The [C++ test targets](cpp/Tests.cmake) follow the runtime domains. The
[model](cpp/model/) covers training, nutrition and body profiles. The
[scheduler](cpp/scheduling/) separates deferred processing, worker faults and
observations. [Serialization](cpp/serialization/) includes the co-save inspector.
Run the configured targets with `ctest --test-dir target/native -C Release --output-on-failure`.

See the [0.4.0 checks](release/0.4.0.md) and the [0.3.1 SE checks](release/0.3.1.md).

## Release checks on SE

For a fresh native build run `python -B development/earn-your-shape/src/test/python/run_suite.py
--native target/native --component target/native/mcm` from the product root.
The command locates the native CLI and co-save inspector, configures the
component checks and reports skipped historical fixtures separately. The
[build guide](../../docs/build.md) describes the native and optional script tools.

The disposable tests use a private build of [LPReleaseRead.psc](papyrus/LPReleaseRead.psc)
to expose actor-based getters and a bounded menu wait to Skyrim Autotest.
Compile LPReleaseRead against the product Papyrus sources, Bethesda
scripts and the [test-only declaration](papyrus/imports/NiOverride.psc).
RaceMenu supplies the actual runtime function. Never build or deploy that
declaration as NiOverride.pex. The game installer excludes these test probes.

Use [modes.py](release/modes.py) to write a fresh scenario with the installed
mode as its first argument and a new JSON path as its second. Mode 0 expects
the SkyUI option, 1 expects no ESP, and 2 expects SkyUI plus Bethesda's
Survival Mode installed but initially off. Stage the clock helper for mode 1.
All three require owned save/load support in a disposable test profile.
Mode 0 also opens the actual [SkyUI panel](release/skyui.py), checks the
registered mod and English labels, changes modes and verifies the native
value and rendered text again after save/load. Use a clean profile where
Earn Your Shape registers first. Unexpected entries fail the scenario.

For a single installation with SkyUI and the default muscle-only configuration,
use the `--via-menu` option for modes 1 and 2. This checks the in-game selectors
before testing meals. Register only the read-only actor getters of LPReleaseRead
in Autotest subject_reads. Never poll Settle, mode or scope changes, movement
or inventory commands. For Survival, also provide the read-only LPReleaseSurvival
helper and the verified localized text and ordered choices from Survival_StartPrompt.
See the [actual SE checks](release/actor-scope.md).

The [actor scope scenario](release/actor_scope.py) requires the menu, default
player-only settings, HIMBO with ArmsFore, LPReleaseRead and a clean QASmoke
world. Generate its JSON with one output path. Use only a managed, disposable
test profile in the shared launch queue. The scenario checks both selectors,
save/load and independent resets. It moves Faendal into the disposable world,
recruits and dismisses him, checks his own training and tests exclusion and
re-entry with the RaceMenu key. Never run these steps on a personal save.

For the optional outdoor portion of mode 2, also compile and stage
[LPReleaseSurvival.psc](papyrus/LPReleaseSurvival.psc) in that test profile.
Supply `--survival-prompt <local-file>` only after verifying the localized
Survival_StartPrompt record in the installed creation. Its JSON fields are
`text` (exact full body) and `choices` (ordered affirmative and negative
button labels). The script checks the full dialogue twice before accepting
the first button in a new, disposable world. It reads the two official
globals without ever writing them. Review the before/after hunger readings.

For fast travel on SE, build separate `menu`, `journey` and `rates` scenarios with
`python -B development/earn-your-shape/src/test/release/fast_travel.py <case> <new-scenario.json>`.
Use an empty local-save profile with only the EYS menu registered, muscle
only and default settings. Compile LPReleaseRead as a separate fixture
and include Mounted (bool), WhiterunDistance and RiftenDistance (float)
in the registered player reads. For `rates`, include Source (string), ArmCondition
and Reserve (float). Each scenario uses an owned save and load.
The journey marks the initial Survival offer as seen only in this world,
makes both vanilla stable markers available and assigns a vanilla horse to
the player. The `rates` scenario continues on the same horse until the arm
grace period expires. It enables standalone nutrition and compares four
rides at different inactivity rates. No test function submits exercise
or advances the clock.

For VR, generate `vr_gameplay.py <new-scenario.json> --journey` or
`vr_gameplay.py <new-scenario.json> --menu travel`. Both start in RealmLorkhan
with a virtual headset and controllers. Use the installed VR runner with
owned save/load and its DevBench file mapping for the menu check.
After the managed run, put its receipt, config and exact input in the trial
folder as `managed.json`, `config.json` and `scenario.json`. Run
`python -B development/earn-your-shape/src/test/release/check_travel.py <folder>`
before removing the source profile or discarding the restored runtime.
The checker compares walking gain
with elapsed time and requires unchanged condition through mounting and riding.

To reproduce the first-meal regression, pass `--first-meal` to
`actor_scope.py <new-scenario.json>` and register Reserve for the player and
Faendal. The NPC consumes an apple in the call immediately after enabling
nutrition. Only the observation can be polled.

For an independent locomotion regression use
`python -B development/earn-your-shape/src/test/release/movement.py <new-scenario.json>`.
Run this scenario in the disposable muscle-only profile through the same
queue-managed runner. The scenario saves and reloads the disposable world
before testing. Entering a test cell directly from the title screen may
leave SKSE without a session. Four separate forward input pulses request 0.8 seconds
each through the native SE gameplay provider. Each requires displacement
and a confirmed key release. Compare leg and arm condition before and after
loading the owned save. No exercise amount is submitted by this test.

For a separate startup check use `--new-game` with `se_new_game_ui: true`
in the configuration. This stays in the initial world, checks readiness
and skin tone twice and sends no movement or teleport. Compare the two
observed cells and colors. See the [early transition results](release/0.3.0.md).

For the separate 90-day photography scenario, [LPReleaseClock.psc](papyrus/LPReleaseClock.psc)
is a test-only global script. It accepts only the disposable QASmoke cell
and the default time scale of 20. It advances the clock by up to 2.1 game
days per call with a bounded temporary time scale, then restores and verifies
20. A target is an absolute game day including its fractional part. Check that
the world is unpaused, the first Journal tutorial is closed and the original
time scale has returned. End the disposable session on a timeout and avoid
saving it or repeating an uncertain call. This exercise probes the elapsed
calendar path. Ordinary waiting, sleeping and fast travel are separate cases.

Use a dedicated test profile and fresh disposable fixture. Keep user saves
and the original profiles untouched. Verify the delivered DLL, JSON, profiles
and scripts in the virtual filesystem. For live checks use the shared queue
through the managed runner. Check restoration and closure on every attempt.
The test progression and values are recorded in the
[0.3.0 verification](release/0.3.0.md). For menu screenshots verify
the images themselves in addition to querying GFx values. Avoid engine
screenshot fallback with a reset profile counter. Its default filenames
can collide with existing images in the game directory.

### Reproducing the SE illustrations

For the General page and both SkyUI lists, follow the actor scope setup above.
Use an empty trial directory with an alphanumeric name. Set up its isolated
`config.json`, `profile.txt` and empty `shots` subdirectory as for the other
photographs. Generate the scenario with
`python -B actor_scope.py <trial>/scenario.json --photos` from the release
test directory. Run the managed configuration check before using
`python -B capture.py <trial> <Autotest.cmd> <CaptureClient.exe> --full-client`.
The photo waits follow the GFx labels and selected index checks. Visually
check the actual frames for focus, clipping and overlays. The default
capture remains a centered portrait for body comparisons.

Use a private SE test profile and the queue-managed Autotest runner. The
photo helper observes the Windows Graphics Capture client area for the
exact executable, process ID and process birth time in the managed receipt.
Build the observer in an x64 MSVC shell from the repository root.

```powershell
cl.exe /nologo /std:c++20 /EHsc /O2 /utf-8 /Fo:target\native\CaptureClient.obj /Fe:target\native\CaptureClient.exe development\earn-your-shape\src\test\cpp\capture\CaptureClient.cpp user32.lib windowsapp.lib dwmapi.lib d3d11.lib
```

Create a new trial directory containing `config.json`, `profile.txt`, an
empty `shots` directory and a `scenario.json` from
[photographs.py](release/photographs.py). The script only writes scenarios.
Use separate empty trial directories with alphanumeric names for each run.

```powershell
$photo = 'development/earn-your-shape/src/test/release/photographs.py'
python -B $photo $newCharacterTrial character front angle side full
python -B $photo $trainingTrial series front angle side full --fixture $pair
python -B $photo $foodTrial food front angle side --fixture $pair
```

For the first trial set `se_new_game_ui` to true in the configuration and
start without a fixture. The verified setup uses RaceMenu's initial
male at weight 75. Direct entry into the cell left the player with zero
SkinTone masks despite the correct skin files. Confirm a nonzero mask color
on both sides of the save/load and inspect the head, neck, hands and body.
For subsequent trials use the same owned QASmoke save pair. The local
`$pair` file contains `saveStem`, `essSha256` and `skseSha256`. Configure
the matching private fixture directory and verified load confirmation.
Do not bundle that save. The food trial compares the trained actor before
and after 42 separate food events.

Use a fully covered, morph-enabled body. Verify both NIF weights,
their TRI, texture sets, plugin and scripts through VFS pins. Compile the
read and clock helpers separately and stage them only for this test.
Validate the scenario with the installed Autotest `config-check` first.
Run `python -B development/earn-your-shape/src/test/release/capture.py <trial> <Autotest.cmd> <CaptureClient.exe>`.
The script submits one managed run with the requester Earn Your Shape.
It never acquires a second reservation. Review the before/after fields of
each camera marker, the actual frames and the restoration receipt. A window
capture does not guarantee synchronization with a particular render frame.
Keep selected illustrations and a concise result. Remove disposable sessions
after checking restoration, queue closure and unchanged save inventories.

## Earlier verification plans

Offline native tests run with the production core and configuration parser.
Build Release and run CTest through development/earn-your-shape/tools/build.py; assertions are not
used as the test oracle, so Release does not erase the checks.

CoreTests covers exponential growth/decay, grace overlap, partition invariance,
per-day regional caps and isolation, below-initial condition, invalid inputs,
signed bounded morph projection, zero-preserving limits and stable serialization.
The shared-evaluator binding regression checks named target order, positive and
negative endpoints, asymmetric signed bounds, tiny unpruned coefficients,
DBL_MAX cancellation with optional reserve, explicit neutral output/owned-key
cleanup and empty checked matrices through the production `lp::evaluate` API.
It also checks optional standalone/Survival reserve, food/exercise balance,
partitioned time, unavailable providers, independent muscle quotas and activity
expenditure after a quota is exhausted. Schema-1 records migrate to neutral
nutrition at their saved day; schema-2 nutrition corruption is rejected atomically.
It checks all truncated prefixes, single-bit changes at every byte, and
checksum-valid malformed payloads without partially overwriting decoded state.
ConfigTests parses the actual shipped JSON profiles, rejects invalid catalogue
changes, and exercises locomotion exclusions and weapon-hit classification.

## Frozen projection dependency

Run `python -m unittest discover -s development/earn-your-shape/src/test/python -p test_projection_dependency.py`.
These standard-library tests mock all network access and use temporary source
fixtures. They check complete verified acquisition, offline cache reuse, corrupt
or missing cache/override rejection without fallback, interrupted and oversized
downloads, manifest/pin disagreement and simultaneous publication. No sibling
CLAW checkout, compiler, game installation or external dependency prefix is used.

## Background runtime checks and load measurements

CTest additionally runs `DeferredTests`, `ObservationTests` and `SchedulingTests`.
Deferred compares chronological mixed activity/food/time against sequential core
results for all four actual body profiles, preserves in-flight save prefixes,
exercises A→B→A/new-game/retirement/weak-handle renewal, stale policy tokens,
pause/rebase, atomic selection batches and 4096 actors under normal/control/emergency
queue pressure. Observation checks bounded receipts, participant counts,
identical live/reloaded timestamp assignment across midnight, schema corruption,
malformed/deep JSON, invalid UTF-8 and 1000 arbitrary buffers. Scheduling tests the
complete scope truth table and the production MorphQueue's fairness, coalescing,
deletion and actor/time budgets with an explicit fake provider clock.
Ordinary-action batch admission tests atomic two-actor pressure/retry, duplicate
actor chronology, global/per-actor/byte/sequence bounds and unchanged checkpoints
after refusal. Inbox acknowledgment tests repeated refusal and a throwing
preparation callback. An integrated blocked-hit/API/food sequence crosses midnight
with a full defender queue and a paired save/load; both actors match the exact
sequential core result without missing or repeated training.

`WorkerFaultTests` injects allocation failures only in a separate test executable.
It checks retained commands during failed calculation and publication, recovery
with concurrent admission, stale work after restore or actor renewal, and result
drain under allocation failure. Recovered state is compared with the sequential
core result.

Run the actual Release executable:

```text
earn-your-shape-deferred-tests --benchmark <report.json>
```

It emits four zero-delay stress workloads (1/16/256/4096 actors) and a nominal
2000 ms delay workload, comparing exact production results with the sequential
oracle. Metrics distinguish per-attempt admission latency, explicit retries,
worker wall time, whole-process CPU/working-set/private bytes and snapshot/codec
cost. Producer, oracle and JSON memory belong to the process measurements; coarse
Windows CPU accounting is not a per-thread meter. Idle numeric job count is more
precise than a claim of zero process CPU. Results do not measure SKEE, actual
engine capture, frame times or anatomy. See [deferred-runtime.md](../../docs/deferred-runtime.md).

## Deferred-state design examples

`python development/earn-your-shape/src/test/python/matrix-state-cases.py --native <workbench-CLI.exe> --output <report.json>`
drives the actual C++ JSONL CLI through four bounded cases: lifetime totals lose
daily quota resets; daily totals plus last-activity time lose earlier grace
refresh; meal/expenditure totals lose saturation order; lazy elapsed-time catch-up
matches partitioned idle advancement within tolerance. The explicit probe
activity and standalone nutrition override belong only to these examples.
No Python simulation formulas, NPC runtime, worker or performance claim is added.

## Stock pacing and nutrition reference

`python development/earn-your-shape/src/test/python/stock_pacing.py --native <workbench-CLI.exe> --wasm-plugin <plugin-directory> --output <report.json>`
checks the shipped rules and profiles with explicit workouts over 21 game days,
idle decline and a separate long break after training. It uses the same
`development/earn-your-shape/src/test/resources/stock-pacing.json` operation lists as the Morphbench
calibration capture, so actual geometry can be compared to identical numerical
conditions. The receipt records source/configuration and transport hashes,
all four profiles' morphs, and the native/WASM numerical comparison. The
nutrition cases change only the configured mode. They model meals, exercise,
deprivation and unavailable Survival using supplied samples. Real game event
delivery, timing, outfit fit and rendering still need independent evidence.

## Inspect owned SKSE co-saves

`earn-your-shape-cosave-inspect <co-save.skse>` reads the SKSE format-1 envelope
and isolates the Earn Your Shape block by serialization UID. The same production
C++ decoders validate LPDF, LPST and LPIN. The tool reports each actor's saved
conditions, reserve, clock and queue counts. Read-only input is bounded at
256 MiB. It refuses malformed, incomplete or invalid-marked LP data and omits
other plugins' payloads. It does not resolve saved FormIDs into a running game.

The [A/B persistence case](../../docs/testing/nutrition-boundaries.md) uses this inspection
to compare owned save bytes with committed player state before saving and after
loading. CTest covers envelope boundaries, exact plugin ownership, paired record
requirements, checksum errors and rejection of invalid-marked state.

## What the actor integration fixture measures

In QASmoke, `LPActorIntegrationQuest` freezes two independent humanoid NPCs,
waits for the API and their records, and submits `"smithing", 100.0` once
through `SubmitActivityFor` for the trained NPC. The control receives zero
submissions. The fixture checks cached regional condition for the trained NPC,
control and player. Independent SKEE readback compares seven HIMBO morphs on
the two actors with the numerical oracle and checks both actor weights.

The fixture directly supplies the Papyrus activity. Native movement sampling,
hit/block delivery, consumed-food events, Survival Mode and workbench craft
detection require their own evidence. Automatic smithing is outside the
implementation. This scenario also does not call the player-only
`SubmitActivity` wrapper or establish persistence through a save/load cycle.

## In-game scenario to qualify separately

The [SE ground movement and idle subject](../../docs/testing/player-dry-motion-checkpoints.md)
defines the short ordinary-input route, owned co-save, three waits and keyed
leg morph evidence for stock HIMBO.

The [BHUNP idle photo subject](../../docs/testing/player-bhunp-idle-photo-checkpoints.md)
binds two same-player originals to fourteen ordinary waits, a neutral co-save
and the native passive model.

The [four-body photo matrix](../../docs/testing/four-body-photo-checkpoints.md) binds front
and side captures for each of three shapes to the original calendar, player,
wardrobe and Earn Your Shape observations.

No test order, profile installation or launch is performed by these sources.
For a new Skyrim Autotest scenario record exact DLL/PEX/config hashes,
runtime/SKSE/Address Library/RaceMenu/body/TRI and equipped-outfit identities.
Treat SE, AE and VR runtime acceptance independently.

1. Load a controlled humanoid player with a known preset and a separate test
   morph key. Record all six condition values and per-key morph values. Baseline
   Earn Your Shape contributions must be zero; the separate key must survive.
2. Perform measured running, swimming, melee hits, bow hits, bow bashes and
   incoming blocks. Verify affected regions and daily caps. Repeat idle/menu,
   mounted, falling and cell-transition controls. Inspect native log/event
   delivery as well as numerical output; do not infer delivery from a unit test.
3. Sleep/wait across grace and multiple days. Confirm below-initial condition,
   bounded visual contributions and no locomotion credited for time skips.
4. Save/reload, return to menu/new-game, and load another save. Confirm state
   separation, quota persistence and rejection of old queued activity. Exercise
   a deliberately invalid record in a separate fixture and resave it; failure
   must remain durable rather than becoming a fresh character.
5. Switch valid profile/config, try an invalid profile, disable/re-enable. Confirm
   stale owned morph names clear, unrelated keys remain, and invalid settings
   retain the preceding catalogue. Equip several morph-enabled outfits and
   replace/reload 3D; observe at most the intended reconciliation cadence.
6. Manually inspect front/side/back and first-person views at negative/zero/
   positive condition for each selected body. Numerical correctness cannot
   establish anatomy, clipping, first-person visibility or satisfying pacing.
   Record skin/normal-map influence separately from geometric morphs.

No fake runtime pass should be substituted for the unexecuted steps above.
