# Earn Your Shape editor for Morphbench

This optional editor belongs to [Earn Your Shape](../../README.md). Install
its ZIP into Morphbench. Skyrim uses the single game FOMOD independently.

An offline activity and body-morph workbench for Earn Your Shape. The native mod's
actual C++ simulation, configuration parser, activity classifiers and state codec
are compiled into embedded WebAssembly. JavaScript supplies UI and scoped Morphbench
preview operations, with no second simulation formula.

Match **Training detail** to the game installer. The editor switches between six
regions and six regions plus six muscle groups, then replays the same plan.
The [matrix](src/main/docs/workbench.md#export-to-the-native-mod) exports the
selected configuration. The [regional guide](../earn-your-shape/docs/regional-muscles.ru.md)
explains the profiles and save formats.

## Compare two bodies

Select a profile, check the suggested NIF and choose **Запуск симуляции**.
The left body stays at its original shape. The right plays the ordered list
in about eight seconds after calculation and loading. Select **Открыть пару**
to inspect the two models first.

| Tab | Try it |
| --- | --- |
| [Симуляция](src/main/docs/images/simulation.png) | Play the default 30 days of swimming. Switch to **Мышцы и жир**, add **Еда** with **+** and enter 5 to compare daily meals with the same workout. |
| [Матрица](src/main/docs/images/matrix.png) | Change growth rates, activity weights or morph coefficients. Download **EarnYourShape-Matrix.zip** through MorphBench for use as a settings override in Skyrim. |

![Initial and trained HIMBO shapes alongside the action list](src/main/docs/images/simulation.png)

In the development build, [MorphBench 0.11.0](https://github.com/Vhodnoylogin/morphbench/releases/tag/v0.11.0)
with SDK v1 was tested against HIMBO, CBBE, 3BA and BHUNP. The illustrations
show the installed HIMBO NeverNude body. No NIF or TRI files are included.
The earlier Living Physique 0.3.0 editor was also tested on RC2 and RC3.

See the [workbench guide](src/main/docs/workbench.md), [build instructions](src/main/docs/build.md)
and [test procedures](src/test/README.md).

Independent model previews use
fixed NIF geometry and Morphbench's browser TRI deltas. RaceMenu, SKSE lifecycle,
game activity capture, animation and physics require separate game testing.

Production source belongs in `src/main/`, tests in `src/test/`, generated packages,
compiler output and reports in ignored `target/`. Native inputs come from this same Earn Your Shape checkout and are hash-pinned.
The editor lock pins the native source baseline and the three shared CLAW
projection inputs. Native and WASM compile the same v1 numerical evaluator,
including signed endpoints, compensated reduction, clamps and float32 results.
Use the sibling CLAW checkout described in the build guide or supply
its `development/common part` directory with `--projection-dir`.
The host needs neither the game DLL nor the CLAW mod.

At each endpoint, hosts advertising `previews.morphs.batch` receive a shared
input revision. During playback only the right side receives slider updates. The editor checks the revision and both returned morph maps.
On hosts with `previews.snapshot`, geometry measurements for the two models
belong to one host revision. A stale response invalidates the measurement.
Older SDK v1 hosts keep the per-shape geometry route.

See the [user guide](src/main/docs/workbench.md) and [build instructions](src/main/docs/build.md).

The editor preserves schema-2 athletic and nutrition layers,
common output bounds and inherited/per-row S responses while editing. Zero links
are omitted on export. Legacy schema-1 configurations remain editable. The compiled evaluator supplies all simulation results.

The editor is now called **Earn Your Shape**. Its MorphBench ID remains
`living-physique` so an update replaces the existing editor. Load
`EarnYourShape-MorphBench-0.4.0.zip` through the plugin menu.

## Source layout

[main.js](src/main/web/main.js) coordinates the active session. The [transport](src/main/web/workbench.js)
owns LPST imports, trace limits and replay. Changing the rules replays the original
steps. Changing the body profile reuses the confirmed state when the trace
is complete. Imports with a shortened history replay before reuse.

- [editor/](src/main/web/editor/) builds the fields and writes sparse profile rows.
- [preview/](src/main/web/preview/) owns SDK handles, checks morph names and reads geometry.
- [ui/](src/main/web/ui/) connects the form, comparison controls, reports and exports.
