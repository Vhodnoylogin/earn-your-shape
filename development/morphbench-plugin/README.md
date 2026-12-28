# Living Physique editor for Morphbench

This optional editor belongs to [Living Physique](../../README.md). Install
its ZIP into Morphbench. Skyrim uses the single game FOMOD independently.

An offline activity and body-morph workbench for Living Physique. The native mod's
actual C++ simulation, configuration parser, activity classifiers and state codec
are compiled into embedded WebAssembly. JavaScript supplies UI and scoped Morphbench
preview operations, with no second simulation formula.

The 0.3.0 editor was tested with HIMBO, CBBE, 3BA and BHUNP in
[MorphBench 0.11.0](https://github.com/Vhodnoylogin/morphbench/releases/tag/v0.11.0)
using SDK v1. RC2 and RC3 also passed. See [tests](src/test/README.md).
The workbench edits both matrices, regional growth/decline rates, grace and
quotas with an immediate C++ scenario preview. It exports native settings.json
and body profile JSON files, alongside replayable workbench reports. Optional
nutrition has standalone, read-only Bethesda Survival and automatic source modes;
food and per-activity energy costs change the reserve. A sustained deficit
reduces training gains and costs muscle. The ordered sequence editor combines movement minutes, combat events or
estimated hit cadence, food item counts and explicit game-time waits in a single
before/after comparison. Profiles cover limbs, chest, core, back and glute shape; dedicated back
detail depends on the body family. Per-action load acceptance and scenario history
remain visible. Time is an explicit manual game-day clock
with hour/day advancement. Stronger dedicated mass targets preserve the authored
frame; comparison cameras compensate automatic fitting to retain neutral world
scale, with front/side/back and torso controls.

This is a development tool, not game qualification. Independent model previews use
fixed NIF geometry and Morphbench's browser TRI deltas. RaceMenu, SKSE lifecycle,
game activity capture, animation and physics require separate game testing.

Production source belongs in `src/main/`, tests in `src/test/`, generated packages,
compiler output and reports in ignored `target/`. Native inputs come from this same Living Physique checkout and are hash-pinned. No body meshes or TRI assets are bundled.
The editor lock pins the native source baseline and the three shared CLAW
projection inputs. Native and WASM compile the same v1 numerical evaluator,
including signed endpoints, compensated reduction, clamps and float32 results.
Use the sibling CLAW checkout described in the build guide or supply
its `development/common part` directory with `--projection-dir`.
The host needs neither the game DLL nor the CLAW mod.

On hosts advertising `previews.morphs.batch`, paired previews share a monotonic
input revision. The editor checks the revision and both returned morph maps.
On hosts with `previews.snapshot`, geometry measurements for the two models
belong to one host revision. A stale response invalidates the measurement.
Older SDK v1 hosts keep the per-shape geometry route.

See the [user guide](src/main/docs/workbench.md) and [build instructions](src/main/docs/build.md).

The editor preserves schema-2 athletic and nutrition layers,
common output bounds and inherited/per-row S responses while editing. Zero links
are omitted on export. Legacy schema-1 configurations remain editable; the compiled evaluator supplies all simulation results.

## Source layout

[main.js](src/main/web/main.js) coordinates the active session. The [transport](src/main/web/workbench.js)
owns LPST imports, trace limits and replay. Appending days to an unchanged
session stages a private copy. Rule changes replay the original steps, as do
batches following a profile change or an import with a shortened history.

- [editor/](src/main/web/editor/) builds the fields, writes sparse profile rows and creates calibration scenarios.
- [preview/](src/main/web/preview/) owns SDK handles, checks morph names and reads geometry.
- [ui/](src/main/web/ui/) connects the form, comparison controls, reports and exports.
