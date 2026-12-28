# Use the Earn Your Shape workbench

Install the generated plugin ZIP or folder using Morphbench's Plugins menu, enable
`living-physique` and open its workspace. WebAssembly policy and independent
previews, detached geometry and view setters are required. The current development build
was tested with MorphBench 0.11.0. On hosts that advertise
`previews.morphs.batch`, it sends both views together and verifies the input
revision and the two sets of returned values. When `previews.snapshot` is
available, a measurement reads both geometries from one revision. If a view
changes during the operation, reapply the pair and measure again. The plugin
has no network requests, game dependencies or model assets of its own.

## Set up a comparison

Choose a body profile, review the model and select **Открыть пару**.
The selector suggests a matching body file with a TRI. It prefers the current
MorphBench NIF when the path matches, then uses body filenames and pack names.
Hands, feet and outfits are available under other models. Custom names can be
selected manually. The suggestion is only a hint. The editor reads the morph
names on both previews and checks the complete profile before writing anything.
It supports HIMBO, CBBE, 3BA and BHUNP. Classic UNP has no supported descriptor.

The left model keeps the NIF's original geometry. The right shows only the
workbench's contribution. Opening applies the current result. **Автообновление**
controls later changes. With it disabled, select **Применить** to update the
mesh. **Не применено** means the right model still shows an earlier result.
Measuring requires the current morph values on the model.

The host links orientation. The editor keeps scale and projected centre aligned
when either view moves, compensating for automatic framing of deformed geometry.
The front, side, back and torso buttons position both cameras. **Выровнять**
restores framing from the left preview. Disable focus and collider overlays for
these calculations. The capture helper also uses `preview-framing.js`. It adjusts
cameras without editing meshes or rendered pixels.

## Daily training

**Тренировки** always starts at day zero. Compare the three 30-day examples.

| Example | Exercise per day | Nutrition |
| --- | --- | --- |
| [Плавание](images/training.png) | Swim for 600 real seconds | Off |
| [Плавание + еда](images/nutrition.png) | Same swim | Standalone, five portions |
| Только еда | None | Standalone, five portions |

Each preset sets the activity, duration and **Питание** option. The latter also
applies to other tabs and exported settings. Review the mode before exporting.
With the default rules a ten-minute swim costs 0.48 portions in addition to
the three daily portions. The reserve is a bounded simulation value. It is
not a body fat percentage.

Each day advances the clock by one day and applies the specified workload,
then meals if enabled. A daily total above `maxMeal` is split across feeds on
that day. Choosing **Без тренировок** or entering zero units advances time with
no exercise. Zero days skips the course. A final pause advances time without
exercise or meals. The day slider replays the plan from the original body.
Neither waiting in the browser nor changing tabs advances the manual clock.

## Manual steps and diagnostics

1. Open **Вручную**. Inspect **Вклад следующего действия** to see requested,
   accepted and capped loads, remaining quota and condition change. This calls
   the C++ evaluator without committing the action. The activity matrix shows
   load per unit as `scale * weight`. Movement uses real seconds, combat uses
   counted events, and smithing or custom activities use integration events.
2. Apply one action at the current game time, advance hours or days, or repeat
   an action daily. Each repetition advances one day before applying the action.
   Activity alone does not move the game clock. Daily quotas reset at integer
   day boundaries. Inactivity and decline use fractional days.
3. Inspect each region. Zero is its starting condition. A region can become
   less developed than its initial shape. The signed coefficients at +1 and −1
   are bounded per morph. The last-step table separates elapsed time from
   training.
4. Open **Проверка и файлы** to check a 192-byte save/load roundtrip (legacy
   176-byte records migrate) or measure vertex displacement from the NIF.
   The measurement includes every shape and rejects a changed morph vector.
5. Save `EarnYourShape-workbench.json` to retain the validated scenario,
   manual state, configuration, source pin, trace and optional measurements.
   The host prepares a download and the JSON remains available to copy.
   Importing a report restores the scenario. A full `{settings, profiles}`
   configuration starts a neutral manual simulation. A raw settings or profile
   file replays the current scenario. Invalid input retains the validated state.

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

## Compare a sequence of interactions

Open [**Очередь**](images/queue.png) to add, copy, reorder and remove steps. Each run
starts from the original body at day 0. The existing pair shows that original
on the left and the final result on the right. The manual clock and history
remain available under **Вручную**. The latest operation history
follows the sequence while its result is selected.

- Motion steps accept seconds or minutes of real movement. The kernel receives seconds.
- Combat accepts exact event counts or estimated real minutes with a user-set
  cadence of counted hits per minute. The editor rounds their product to a
  whole event count. Integration actions take their submitted event counts.
- A food step takes a whole item count. Each item uses the effective native
  `foodPortion` setting and produces its own feed operation. Choose standalone
  nutrition or supply a valid Survival sample for a nutrition result.
- Pauses advance the game clock in minutes, hours or days. Action and
  food steps use the current game day. To distribute workouts across several
  game days, insert waits between them.

The example runs five minutes of swimming, ten minutes of melee at twelve
counted hits per minute, four food items and thirty game minutes of inactivity.
The resulting C++ requests are 300 swimming seconds, 120 hit events, four
individual portions of the configured size, then a `30 / 1440` game-day advance.
Set **Повторений** to repeat the sequence in order, then press **Показать итог**.
Edits remain pending until then. A failed step keeps the last valid result.
The limit is 2048 C++ operations, counting every repetition and food item.
Older reports without `cycles` play once.

Report export includes the last run's editable steps as `interactionSequence`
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

Edits to a rule replay the selected plan from its original state. The manual
clock, daily plan and last calculated queue remain separate.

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
selector. Use these paths in the installed mod.

```text
SKSE/Plugins/LivingPhysique/settings.json
SKSE/Plugins/LivingPhysique/profiles/<profile-id>.json
```

The native archive already supplies the other profiles. Preserve its filename and
maleProfile/femaleProfile selections when replacing an edited file. These exports
contain both muscle matrices/rates and optional nutrition settings/coefficients.
Use the mod's ReloadConfiguration API or reload the game after installing them.
The host prepares one explicit download at a time through `exports.prepare`.
Export `EarnYourShape-configuration.json` to continue editing the full configuration. Raw settings and profile exports can also be
loaded directly through Import JSON. An imported profile replaces the entry with
the same profile ID or adds it to the catalog.

## Food, body reserve and activity energy

Nutrition starts off. Standalone simulates portions consumed and elapsed game
days. Survival requires an available enabled provider. Auto uses standalone
when Survival is known to be off. The manual sample supplies provider status,
normalized hunger and the stage-1 threshold throughout the daily plan and queue.
Manual actions keep the sample used for each step. Only the in-game adapter
reads the Bethesda globals. Unreadable data from an enabled provider freezes
the reserve.

Enter meals with **Поесть**, daily portions or a food step in **Очередь**.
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
