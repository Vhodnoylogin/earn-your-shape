# Offline verification

Use Node.js with Playwright and its Chromium installation, or set LP_PLAYWRIGHT and LP_CHROME. Run from the editor folder. Browser output defaults to target/evidence. For an external destination set LP_EVIDENCE_ROOT to a dedicated folder and use a child of it for each run.

The [Node runner](node/offline.cjs) orchestrates [native and WASM model checks](node/workbench/),
[detached preview checks](node/preview/) and a [shared test harness](node/support/).
Both entry modes use the same preview assertions.

Run `python -B src/test/test_component.py` for the checkout, source-lock and output checks.
Run `node src/test/node/offline.cjs --previews-only` to exercise the SDK
boundary without WASM or a native build. The cases cover duplicated handles,
unconfirmed slider values, sparse zero entries and a superseded edit while
the host is reading or writing. A confirmed rollback preserves the last valid
form and its two previews. A failed rollback closes only those owned previews.
This reports to stdout and leaves native/WASM parity results untouched.

Run `node src/test/node/host-preview.cjs <trusted-morphbench-checkout>` to load
the real host, slider and geometry code against one synthetic vertex. The test
reports source hashes. It simulates the DOM, camera, discovery and transport.

The parity tests use the actual generated WebAssembly and the exact native JSONL comparator.
Build both targets before running these commands from the editor directory:

```powershell
node src/test/node/offline.cjs target/plugin '../../target/native/Release/earn-your-shape-workbench-cli.exe'
node src/test/node/playback.cjs target/plugin
node src/test/browser/run.cjs --url http://127.0.0.1:55572 --output 'target/evidence/results-final'
node src/test/browser/matrix-time-ui.cjs --url http://127.0.0.1:55572 --output 'target/evidence/ui'
```

Use the regular catalog for `offline.cjs`. For a paired regional preview run
`node src/test/node/regional-editor.cjs <built-editor-directory>` in addition.
Use `--models <file.json> --screenshots off` on both browser runners with an
installed reference catalog. Add `--regional required` to `run.cjs` for the
[three calibrated families](../../../earn-your-shape/src/test/regional/README.md). This
drives full UI workouts, then compares isolated limb channels on a disposable
SDK preview. The test records counts and maximum displacement, without
saving vertex arrays. Use the supplied preview to reproduce the measurements.
A custom wardrobe may deliberately disable one of the test channels.

The first suite compares the shared C++ on four supported profiles with absolute
and relative tolerance 2e-12, checks codec roundtrips/corruption, input atomicity,
classifiers and preview lifecycle in a detached SDK mock. It records the actual
instantiated WASM byte hash and native/source/asset identities in
`target/test-results/offline.json`. Numerical tolerance allows different platform
`std::exp` implementations; exact equality in measured cases is not a universal
bit-identity claim.

The Node playback suite checks timeline endpoints, slow writes, cancellation,
all 16 body/mode combinations, long wait samples, a 2048-step run, report
download size and import, legacy calibration and safe matrix ZIP entry names.
It compares the full animation result to single-step C++ calls.
The offline suite also compares the native and WASM sequence operation against
individual calls, including failed groups.

The browser runner installs/updates only `living-physique` in the explicitly
selected loopback host, using the public plugin HTTP routes. **Use a private
development host**, since installation changes that host's plugin registry.
It starts an isolated headless system Chrome profile and closes it on completion;
it never attaches to existing user tabs or starts Skyrim. Playwright and Chrome
are external dependencies (`--playwright` and `--chrome` override local defaults).

Point a private Morphbench host at the installed NeverNude BodySlide outputs
through its catalog subdirectories. The browser runners `run.cjs`,
`editor-ui.cjs`, `matrix-time-ui.cjs`, `interaction-sequence.cjs` and
`calibration-capture.cjs` share the same `--models <file.json>` option.
Use the keys `himbo`, `cbbe`, `3ba`, `bhunp` set to each corresponding
catalog-relative NIF path. Keep each matching TRI in the installed mod. No
staging of game models is needed. Use `--screenshots off` for numerical
verification and add `--snapshots required` when testing the RC3 or 0.11.0 snapshot
capability. RC2 exercises the per-shape fallback. Keep browser profiles,
local paths and raw reports outside version control.

Run `node src/test/node/regional-editor.cjs <editor-directory>` on the
built editor. For a real host pass `--regional required --snapshots required`
to `run.cjs` with your covered HIMBO, CBBE and 3BA models. The test
compares matched exercise pairs on the limb channels. BHUNP keeps the standard
mapping. For the independent native trajectories see
[`check_training.py`](../../../earn-your-shape/src/test/regional/check_training.py).

The runner drives actual iframe controls and public SDK calls: paired previews,
30 daily swimming sessions, caps and positive condition, vertex deformation,
unchanged baseline, exact LPST roundtrip, 60 days of inactivity below baseline,
wrong-body rejection, scoped cleanup and stale measurement invalidation. It
checks actual sandbox/CSP and browser failures, retains report snapshots and
screenshots, and verifies that the host main model remains unchanged.

The matrix/time runner uses the already-installed plugin, without replacing it.
It verifies matrix cells and rules against C++ `describe`, single-action predictions,
daily-cap and fractional-clock behavior, exact grace boundary, below-baseline
decline, action/time trace metadata, signed CBBE coefficients, equal-world camera
framing and narrow inspector layout. Camera math in `src/main/web/preview/framing.js`
is shared by the product and capture helper; the offline suite also checks a
synthetic shifted/scaled-cloud counterexample to equal raw camera zoom.

Successful automation establishes calculation and preview operation. Untextured
fixed-NIF screenshots do not accept artistic quality, morph pacing, RaceMenu
composition, runtime skinning, animation, physics or native game integration.

`interaction-sequence.cjs --url <private-loopback-host> --output <evidence-dir>
--zip <exact-addon-archive> --model <catalog-relative-HIMBO-path>` drives the mixed interaction sequence in the installed
add-on. It verifies both preview contributions, vertex changes, invalid-draft
preservation, step order, deterministic repeat, report import, rule-edit replay
and scoped cleanup. It retains the actual UI and numeric result. The offline
suite independently compares the sequence's expanded C++ requests with the
native CLI on all four supported body profiles.

The same browser test drives both tabs, the action/quantity list, meals,
no exercise, unit changes, cancellation, skip, keyboard navigation, cycle
limits and report import. It measures full playback of one, sixty and
2048 operations with a real clock and samples both live morph vectors.
It downloads and reimports the longest run. The narrow layout check waits
for the iframe's actual width after each resize.
On a host with snapshots, both previews take turns driving orientation,
scale and pan. The test reconstructs their projected origins from geometry
independently of the plugin. Pass `--screenshots on` on a covered body to
capture the illustrated simulation and matrix panels. Direct game testing is separate.

### Development check on 2026-12-28

MorphBench 0.11.0 and the 0.3.1 development ZIP
(`a3183674583f53948f86d27d606a386180934d07113e3ba0d038adbcf347d593`)
were checked on Windows with Chromium and installed NeverNude BodySlide outputs.
Two complete timing runs measured 8.02–8.14 seconds for playback at 1, 60 and
2048 operations. The longest list took a further 0.69–0.71 seconds to prepare
with the pair already open. The downloaded report reimported with all 2048
commands and the same LPST bytes. An earlier preview load returned
`Failed to fetch` once. Both subsequent runs passed with request monitoring.

The four-model check measured right-side displacement after 30 days of
swimming and 60 further days of rest. Left geometry remained unchanged.
The matrix download contained exactly five native JSON files. The native CLI
accepted it both by itself and over the stock catalogue. All 1503 paired
native/WASM queries passed with zero observed numeric difference. These
checks did not start Skyrim or change game profiles.

## Check the minimum in the installed editor

Use a private MorphBench 0.12.0 host with the built editor enabled, the
Russian interface and the [BodySlide test output](../../../earn-your-shape/src/test/bodyslide/README.md)
as its model root. Both `original-zero-<family>` and `variant-zero-<family>`
must be available. For each training mode, use a directory containing the
three [local generator](../../../earn-your-shape/tools/bodyslide/prepare.py)
outputs in subdirectories named `himbo`, `cbbe` and `3ba`. Only the JSON
profiles are imported. Point `$native` at the matching workbench CLI.

```powershell
node src/test/browser/minimum.cjs $url $native $standardRoot $regionalRoot
```

Use a loopback URL such as `http://127.0.0.1:55572`. The script drives
24 simulations through the editor, covering two weights, both project
types and both training modes on all three bodies. After 1,200 inactive
days without food, it compares the editor with the native CLI and checks
the unchanged left preview, the right preview's TRI names and values, and
actual vertex motion. It requires no Skyrim installation or game session.

## Visual calibration

Use the installed plugin's actual C++/WASM and the public SDK to capture neutral,
trained and detrained bodies. The optional configuration envelope is validated
by that C++ parser; there is no JavaScript body-condition formula. Each capture
records complete states, morph vectors, source/configuration identity, camera,
lighting and PNG hashes. `--singles true` retains unmodified canvas PNGs for a
slider/blink comparison as well as three-state rows and full-page evidence.

```powershell
node src/test/browser/calibration-capture.cjs --url http://127.0.0.1:55572 --singles true --strictgeometry true --output 'target/evidence/after-final'
node src/test/browser/calibration-capture.cjs --url http://127.0.0.1:55572 --days 365 --rest 3650 --framings body --strictgeometry true --output 'target/evidence/endpoints-final'
node src/test/browser/calibration-gallery.cjs --before 'target/evidence/before-fixed' --after 'target/evidence/after-final' --output 'target/evidence/gallery'
```

`--config <file>` uses a saved `{settings,profiles}` envelope, for example the
retained original coefficients in a before-calibration capture. `--profiles`,
`--views`, `--framings` and `--activity` bound exploratory runs. `--geometry true`
retains full public geometry; ordinary captures retain diagnostics only.

`--fixtures <file>` selects explicit external catalog NIFs by profile. Each
entry has `model` and may include `reference`, the neutral catalog NIF used for
framing. A low- and a high-weight capture can use the same `reference` and
retain the same world scale and projected center in both runs. `visibleShapes`
can select a fixed set of surface shapes for the whole comparison. `outfit:
true` enables a garment capture with the fixture's available subset of the
profile's native values. The report includes the supported and missing names
and verifies the values returned by the scoped preview. Body captures require
the full profile catalogue. The capture tools supply no assets and perform no
animation or collision simulation.

Morphbench normally fits each deformed cloud independently. The capture tool
uses public geometry and camera setters to compensate that fit, retaining the
neutral body's world projection. It records both returned camera settings and
the common world frame, checks fixed neutral landmark projections, and changes
page layout only to give the three canvases equal dimensions. The gallery
validates matching world frames, lighting, raster sizes and PNG hashes before
overlaying images. Raw zoom/pan numbers can differ as part of this compensation.
The gallery starts with a side torso closeup and trained/detrained comparison;
split, hold and blink modes expose local contour changes. The before/after inputs
can compare any two profile revisions with matching capture frames and scenarios.

`calibration-checks.cjs` diagnoses changed triangle area/direction, edge stretch,
geometric boundaries and exact coincident-rest positions. Existing UV splits,
nearly coincident seams and absent adjoining body parts limit interpretation.
These diagnostics supplement direct visual review, not replace it; neither
normal checks nor screenshots prove an absence of self-intersections.


## Matrix editor and nutrition checks

Run src/test/browser/editor-ui.cjs against the already installed reviewed package
before using the editor as a calibration tool. It verifies actual input edits,
latest revision handling, invalid-draft preservation, scenario replay, native JSON
downloads, nutrition controls and owned-preview cleanup. The test also
downloads the matrix ZIP through the host, reads it with Python's zipfile
module (set --python to override the executable), verifies CRCs and checks
all paths and JSON values against the edited configuration. It includes a near-budget
repeat regression to prevent partially committed batches. It reimports the native
settings, profile, complete configuration and report with an open comparison. It
checks both matrices and rates, independent nutrition projection, retained handles,
and removal of stale morph values when a profile drops an output. matrix-time-ui.cjs
retains clock, diagnostics and camera checks against editable inputs.

The offline native/WASM runner also verifies standalone food balance, exercise
expenditure beyond muscle quotas, Survival unavailable/unknown-mode selection,
legacy migration and deterministic edit replay without invented history.

calibration-capture.cjs additionally accepts --scenario <json> with three independent
states named neutral/trained/rested, each a bounded list of explicit activity,
advance or feed operations, plus three literal labels. This names photograph slots,
not simulation formulas. It records exact scenario bytes/hash, config override,
state and source identities. Use an explicit standalone/zero-muscle-decay override
for isolated nutrition pictures; never label these as default nutrition (off).

`scenario-gallery.cjs --training <capture-dir> --nutrition <capture-dir> --exercise
<capture-dir> --output <gallery-dir>` assembles those three scenario types into
one standalone local gallery, verifying report and PNG identities. Use
`gallery-ui.cjs --gallery <gallery-dir> --output <evidence-dir>` for actual Chrome
checks of all 72 selectors, all comparison pairs, split/blink/pointer/keyboard
hold, narrow layout and resource errors. Generated output remains outside Git.

`editor-ui.cjs --url <private-loopback-host> --capture-only true --output <evidence-dir>`
captures five browser viewport screenshots with the requested controls visibly
in frame. This read-only capture path does not replace the functional editor
suite or establish artistic/game quality.

## Layered profile transport

`node src/test/browser/layers-editor.cjs <built-plugin-folder> <report.json>`
checks the actual browser DOM editor against its packaged C++/WASM parser and
scenario replay: both authoring layers, common bounds, inherited/row responses,
sparse export, transient all-zero edits, active-config isolation and legacy format.
It opens no Morphbench host or game and accepts no model/physics appearance.

For a paired comparison of two trusted unpacked editor packages, run
`node src/test/browser/compare-editor.cjs <reference-folder> <candidate-folder>`.
It checks the same HIMBO draft and complete day 31 report on both builds,
alternating the order and discarding two warm-up pairs. It prints the median
of 11 pairs for a draft read, appending one day to 30 prior sessions and the
associated kernel call count. Times depend on the machine and browser. The
comparison checks exact outputs without imposing a timing threshold.
