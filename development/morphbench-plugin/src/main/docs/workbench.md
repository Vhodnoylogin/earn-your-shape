# Use the Living Physique workbench

Install the generated plugin ZIP or folder using Morphbench's Plugins menu, enable
`living-physique` and open its workspace. WebAssembly policy and independent
previews, detached geometry and view setters are required. The 0.3.0 editor
was tested in Morphbench 0.11.0 RC2 and RC3. On hosts that advertise
`previews.morphs.batch`, it sends both views together and verifies the input
revision and the two sets of returned values. When `previews.snapshot` is
available, a measurement reads both geometries from one revision. If a view
changes during the operation, reapply the pair and measure again. The plugin
has no network requests, game dependencies or model assets of its own.

1. Select the body profile and an actual matching catalogued NIF/TRI. The complete
   profile's morph names are checked before the pair can be used. HIMBO, CBBE,
   3BA and BHUNP have supported descriptors; classic UNP remains unavailable.
2. Open the comparison pair. The left model stays at the selected NIF's rest
   geometry. The right model receives only this workbench's morph contributions.
   Orientation is linked by the host. Opening applies the current values.
   Applying the body also compensates
   the host's deformed-cloud auto-fit using public geometry and view operations,
   preserving the neutral model's world scale and projected centre. Front, side,
   back and torso buttons align both cameras. The plugin uses SDK view events
   from either preview to mirror zoom and pan with the same compensation. Use
   **Выровнять** to re-establish framing against the left view if needed.
   Disable focus and collider overlays for this body-only calculation.
3. Select **Вручную** for calibration and individual actions. Expand
   **Настройки, питание и матрицы** on any tab to edit both matrices.
   Every activity cell is regional load per input
   unit (`scale * weight`) before the daily cap. Locomotion quantities are real
   seconds; combat quantities are events, and smithing requires integration API
   events. Unknown custom activities are also labelled integration events.
   The selected action has a dry-run table with requested, accepted and capped
   load, remaining daily quota and condition change. All values come from the
   actual C++ workbench; inspecting this table does not adopt its candidate state,
   append a trace event, change the models or move the clock.
4. Submit an activity at the current game day, advance explicit game hours or
   days, or repeat one activity once per day. The clock is virtual and manual:
   leaving the page open does not advance it. A locomotion duration is workload,
   not a command to advance time. In particular, submitting 600 seconds of running
   does not also advance ten game minutes. Repetition first advances one game day
   and then submits one packet of the selected action, for every requested day.
   This is a deliberate offline scenario, not captured game input or automatic
   Skyrim timescale emulation. Daily quotas reset at integer game-day boundaries;
   grace and decline use fractional game days through the same C++ `advance` call.
5. Advance through inactivity. A region can lose its gains and pass below the
   starting condition. Zero means the initial body, not an empty body preset.
   The rule table exposes regional gain/decay coefficients, daily load cap and
   grace days. The region-to-morph matrix shows each region's signed contribution
   at condition +1 and -1, with explicit per-morph bounds. Values are coefficients,
   not percentages of body volume. The last-result table separates changes caused
   by elapsed time from changes caused by training.
6. Check the manual save/load roundtrip (192 bytes for parent regions, 336
   with regional muscles, 176-byte legacy records migrate) or measure current vertex displacement
   from the selected NIF's rest geometry. Measurements use the public geometry
   API, include every shape, and reject a changed morph vector during the read.
7. Export a report with state, configuration, source pin, trace and optional
   geometry summary. The host prepares an explicit download; the text remains
   available for copying. Import a report to restore its state and preview scenario,
   or a configuration envelope `{settings, profiles}` to begin a new neutral
   manual simulation. Import a raw `settings.json` or body profile to replay the
   current scenario with that file's values. A compatible open comparison updates
   immediately when live application is enabled. Invalid input leaves the current
   simulation intact.

The history shows the latest 20 operations. The exported bounded trace retains up
to 2048 operations including action name, quantity, old/new game day and regional
conditions. `day` remains the new day for compatibility; `fromDay` and `toDay` make
the transition explicit. Reset starts a new trace. Import remains compatible with
older reports: the encoded C++ state and configuration are authoritative, and an
import starts a new trace rather than trusting an unvalidated historic log.

Changing profile or model closes this plugin's previews. Other plugins and the
main model are never write/cleanup targets. Unknown write failures close the
owned pair; cleanup failures retain the handles for a retry.

The preview uses fixed NIF geometry with browser-quantized TRI deltas. It does
not interpolate low/high NIF endpoints, render RaceMenu's aggregate morph keys,
capture Skyrim activity, animate or simulate physics. Numeric condition and
nonzero displacement establish mechanism operation. The shipped profiles have
an initial static visual calibration on the four exact high-weight fixtures;
other presets, weight interpolation, outfits and actual game appearance remain
unqualified. Body-family names alone do not establish equivalent deformation.

## Compare training programs

The default **Тренировки** tab uses the current configuration with nutrition
temporarily off. Select arms or legs, then the workout applied to the right
preview. The two curves and table compare programs. Both previews use the
same NIF, with the starting shape on the left. The graph selector chooses
the condition to plot. Click or drag the chart, use the day slider or choose
a checkpoint. Day 0 is the initial state. Days 1–21 apply one daily workout.
Days 22–42 advance the game day without a workload. The native kernel still
applies the configured caps, grace and decay.

Arm workouts use 48 archery events or 70 blocks per day. Leg workouts use
700 walking seconds or 250 sneaking seconds. Parent loads are balanced for
the shipped settings. The regional preview changes the distribution within
the parent area. A profile using parent weights alone can produce coincident
curves. The workbench indicates muscles with no individual morph link.
Editing a setting recalculates the study. Selecting a day reads the current
series without advancing the manual clock. Reports save the selected
activity and day in `training` and regenerate values on import.

![The training tab showing both arm programs on day 14](images/training.png)

## Compare a sequence of interactions

Use **Очередь** to add, copy, remove and reorder steps. Each run
starts from the original body at day 0. The existing pair shows that original
on the left and the final result on the right. The manual clock and history
remain available under their own preview option. The latest operation history
follows the sequence while its result is selected.

- Motion steps take real seconds or minutes and send the equivalent seconds as workload.
- Combat accepts exact event counts or estimated real minutes with a user-set
  cadence of counted hits per minute. The stand rounds their product to a
  whole event count. Integration actions take their submitted event counts.
- A food step takes a whole item count. Each item uses the effective native
  `foodPortion` setting and produces its own feed operation. Choose standalone
  nutrition or supply a valid Survival sample for a nutrition result.
- Idle steps take game minutes, hours or days. Reports store them as minutes.
  Only these pauses advance the explicit clock. Action and
  food steps use the current game day. To distribute workouts across several
  game days, insert waits between them.

To use the selected training day as a starting plan, choose **Взять программу**
in an empty queue. The first day starts with a one-day pause, then the action.
Changing their order places the last pause after the workout. The queue uses
your own nutrition settings. Set **Повторений** to repeat the whole list.

![The queue repeating a day of rest and 48 archery events fourteen times](images/queue.png)

The example runs five minutes of swimming, ten minutes of melee at twelve
counted hits per minute, four food items and thirty game minutes of inactivity.
The resulting C++ requests are 300 swimming seconds, 120 hit events, four
individual portions of the configured size, then a `30 / 1440` game-day advance.
**Показать итог** applies the entire validated sequence. Edits stay pending until then. An
invalid step keeps the last valid result. A normalized run is limited to the
workbench's existing 2048 C++ operations, including repetitions and individual food items.

Report export includes the last run's editable steps and optional `cycles` count in `interactionSequence`
and the expanded workbench command stream as `interactionReplay`, with an
initial anchor and absolute game day for each operation. The selected result
is `previewResult`. Import and validated matrix edits replay the editable plan
from its initial body to regenerate its command stream and result. Game event
detection is tested separately.

## Edit configuration and inspect an explicit scenario

Both matrices contain mounted numeric inputs. Activity rows edit native scale,
six weights (0..1), and energyPerUnit in abstract food portions per input unit.
Derived load per unit is returned by C++ below each weight. Morph rows edit
above/below contributions for every region, nutritionAbove/nutritionBelow and
individual minimum/maximum clamps. Regional growth and decline rates, grace,
daily cap and nutrition rules are also editable. Values are passed through the
same C++ configuration parser as the mod before adoption.

Editing is debounced and holds one running validation plus the latest pending
revision. It preserves input focus. Invalid or incomplete text retains the last
validated configuration and body and shows an inline error. The complete profile
must exist in both owned previews before a candidate is applied. Host failures
close the owned pair and report preview failure without claiming the validated
configuration was rejected. No other model is a write target.

The default displayed source is an explicit calibration scenario: 30 daily swim
packets of 600 real seconds. Its action, days, units, inactivity and daily food
portions are editable. Changing a rule repeats that scenario from its neutral
origin, making rate edits visible immediately. This does not advance the separate
manual clock or append actions to that manual history. The displayed source and
its actual computed region/reserve values are labelled above the models. Select
Your Scenario to inspect manual history; performing a manual action also selects
it. Uncheck live application to defer model updates until Apply. Geometry export
requires the displayed morph vector to have actually been applied.

New reports retain an explicit initial/decode anchor plus at most 2048 validated
operations; they never reconstruct work from the truncated display trace.
Configuration edits replay those operations into a temporary Simulation and
adopt only a valid complete candidate. Repeating a batch is transactional, so
hitting the operation budget cannot leave state ahead of its mesh. Import checks
that the supplied replay produces the supplied encoded state. Old reports without
replay history anchor at their decoded state: editing rates changes future work,
and does not fabricate that character's unknown past. A separate calibration
scenario remains available for immediate rate comparisons. Reports distinguish
manual result, displayed preview result, preview scenario and measured geometry.

## Export to the native mod

Use Export settings.json for the raw settings object and Export Body Profile for
each edited body's raw profile object. Select the desired profile in the export
selector. Install these files as:

```text
SKSE/Plugins/LivingPhysique/settings.json
SKSE/Plugins/LivingPhysique/profiles/<profile-id>.json
```

The native archive already supplies the other profiles. Preserve its filename and
maleProfile/femaleProfile selections when replacing an edited file. These exports
contain both muscle matrices/rates and optional nutrition settings/coefficients.
Use the mod's ReloadConfiguration API or reload the game after installing them.
The host prepares one explicit download at a time through exports.prepare; its
public SDK supports JSON/XML, so this plugin does not invent an unsupported ZIP
export or bypass its sandbox. The full configuration envelope is separately
exportable for roundtrip editing. Raw settings and profile exports can also be
loaded directly through Import JSON. An imported profile replaces the entry with
the same profile ID or adds it to the catalog.

## Food, body reserve and activity energy

Nutrition starts off. Standalone simulates portions consumed and elapsed game
days. Survival requires an available enabled provider; Auto selects standalone
when it is absent/disabled. The offline sample selector is deliberately manual:
it supplies availability, enabled status, normalized hunger and stage-1 threshold
for a reproducible scenario, and never claims a live connection to Skyrim. The
native adapter reads verified Bethesda globals. Enabled/unknown but unreadable
provider data remains unavailable rather than silently doubling hunger.

Meals use the Feed action or the daily-portions field of the calibration scenario.
Activity has a separate energyPerUnit column; continued admitted work expends
reserve even after a region's muscle-growth quota is exhausted. Reserve below
zero projects depletion, above zero projects fat. The result and forecast display
its source, requested energy and before/after reserve. The finite calculations,
clamps and source choices all come from the actual shared C++.

Standalone defaults require three abstract portions per game day and reach the
negative reserve endpoint after 14 days without food from neutral. These are game
balance units; individual food nutrition is not inferred. Survival replaces basal
demand with its sampled hunger and gates surplus food on a low-hunger band; this
is an approximation, not a query of Bethesda's private Well Fed state. Its meal
event ordering and game delivery require separate qualification. See the native
source's nutrition.md for exact formulas, form identities and limitations.
