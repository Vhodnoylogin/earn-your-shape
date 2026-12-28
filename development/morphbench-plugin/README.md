# Earn Your Shape editor for Morphbench

This optional editor belongs to [Earn Your Shape](../../README.md). Install
its ZIP into Morphbench. Skyrim uses the single game FOMOD independently.

An offline activity and body-morph workbench for Earn Your Shape. The native mod's
actual C++ simulation, configuration parser, activity classifiers and state codec
are compiled into embedded WebAssembly. JavaScript supplies UI and scoped Morphbench
preview operations, with no second simulation formula.

## Compare two bodies

Select a profile, check the suggested NIF and click **Открыть пару**.
The left body stays at its original shape. The right body follows the selected tab.
Moving either camera aligns the other view at the same scale.

| Tab | Try it |
| --- | --- |
| [Тренировки](src/main/docs/images/training.png) | Compare 30 days of swimming with [the same exercise plus food](src/main/docs/images/nutrition.png). Choose **Только еда** to stop training and keep the daily meals. |
| [Очередь](src/main/docs/images/queue.png) | Add a day of rest, a swim and a meal. Repeat the three steps 30 times and select **Показать итог**. |
| Вручную | Inspect the load, apply a single action and advance game time explicitly. |

![Earn Your Shape showing a mixed queue and the initial and resulting HIMBO shapes](src/main/docs/images/queue.png)

In the development build, [MorphBench 0.11.0](https://github.com/Vhodnoylogin/morphbench/releases/tag/v0.11.0)
with SDK v1 was tested against HIMBO, CBBE, 3BA and BHUNP. The illustrations
show the installed HIMBO NeverNude body. No NIF or TRI files are included.
The earlier Living Physique 0.3.0 editor was also tested on RC2 and RC3.

The lower panels contain load and morph matrices, growth and decline rates,
nutrition, history, geometry measurements and exports. See the
[workbench guide](src/main/docs/workbench.md), [build instructions](src/main/docs/build.md)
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

On hosts advertising `previews.morphs.batch`, paired previews share a monotonic
input revision. The editor checks the revision and both returned morph maps.
On hosts with `previews.snapshot`, geometry measurements for the two models
belong to one host revision. A stale response invalidates the measurement.
Older SDK v1 hosts keep the per-shape geometry route.

The editor preserves schema-2 athletic and nutrition layers,
common output bounds and inherited/per-row S responses while editing. Zero links
are omitted on export. Legacy schema-1 configurations remain editable; the compiled evaluator supplies all simulation results.

The editor is now called **Earn Your Shape**. Its MorphBench ID remains
`living-physique` so an update replaces the existing editor. Load
`EarnYourShape-Morphbench-0.3.1.zip` through the plugin menu.
