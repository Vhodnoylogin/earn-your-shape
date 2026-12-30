# Use the Earn Your Shape workbench

Install the generated plugin ZIP or folder using Morphbench's Plugins menu, enable
`living-physique` and open its workspace. WebAssembly policy and independent
previews, detached geometry and view setters are required. The current development build
was tested with MorphBench 0.11.0. On hosts with `previews.morphs.batch` the editor
verifies the returned input revision and both sets of values after a paired write.
When `previews.snapshot` is available, a measurement reads both geometries from one revision. If a view
changes during the operation, reapply the pair and measure again. The plugin
has no network requests, game dependencies or model assets of its own.

## Choose training detail

Use **6 областей** to match Standard training and **6 + 6 мышц** to match
Regional training. The control applies to both tabs. A switch recalculates
the current plan. Activity splits and profiles stay with that choice for
this session. The left model remains the starting point. The right model
shows the result.

On HIMBO, CBBE or 3BA, turn nutrition off. Use a one-day pause and 48
archery events, repeated 14 times. Run the simulation. Replace archery
with 70 blocks and run again. The parent arm input matches, while biceps
and triceps have different shares. For the legs compare 700 seconds of
walking with 250 seconds of sneaking. BHUNP keeps its standard mapping.

On the matrix tab, inherited muscle weights follow their parent until you
override them. Export the activity settings and the chosen body profile
together when you have changed both. Back up your matching ESS and SKSE
files before testing regional settings in the game.

## Set up a comparison

Choose a body profile, review the model and select **Открыть пару**.
The selector suggests a matching body file with a TRI. It prefers the current
MorphBench NIF when the path matches, then uses body filenames and pack names.
Hands, feet and outfits are available under other models. Custom names can be
selected manually. The suggestion is only a hint. The editor reads the morph
names on both previews and checks the complete profile before writing anything.
It supports HIMBO, CBBE, 3BA and BHUNP. Classic UNP has no supported descriptor.

The left model keeps its original shape. The right shows the current result.
Starting the simulation opens a pair automatically if needed. Changing the
body profile or NIF closes the plugin's previews. The main model and other
plugins' models stay untouched. A failed write with an unknown outcome
closes the owned pair. Retry closing if the host rejected cleanup.

The host links orientation. The editor keeps scale and projected centre aligned
when either view moves, compensating for automatic framing of deformed geometry.
The front, side, back and torso buttons position both cameras. **Выровнять**
restores framing from the left preview. Disable focus and collider overlays for
these calculations. The capture helper also uses `preview-framing.js`. It adjusts
cameras without editing meshes or rendered pixels.

## [Симуляция](images/simulation.png)

Each row has an action and a quantity. Select **+** below the last row to
append a new one. Move a row with the arrows or Alt+Up/Down on the action.
Use **×** to remove it. **Очистить** discards the list and resets repetitions.
The last completed result remains available until a new run succeeds.

| Action | Unit | Effect on game time |
| --- | --- | --- |
| Walk, run, sprint, swim, sneak | Real seconds of movement | None |
| Combat | Counted events such as hits | None |
| Smithing and custom integrations | Events submitted by the integration | None |
| Еда | Whole food items, each worth `foodPortion` portions | None |
| Пауза | Game hours, days or minutes, as selected | Advances the clock |

Run the default list to see the effect of swimming for 600 seconds each day
for 30 days. The first row advances one day. The second row applies the swim.
**Повторы списка** repeats those rows in order. Without a pause all workouts
fall on the same day. Regional quotas reset at integer day boundaries.
Inactivity and decline use fractional days. The limit is 2048 operations
including every repetition and individual food item.

Select **Запуск симуляции**. Each run starts at day 0 with the original body.
**Показать итог** jumps to the calculated endpoint. **Остановить** restores
the previous result. A failed step does not commit a prefix of the list.
Older lists with minutes of movement or a hit cadence import as explicit
seconds or whole event counts. A missing repeat count means one pass.

### Timing and accuracy

The editor calculates the ordered steps in C++ before playback. Loading a
model and calculating the result take additional time. The eight-second
animation budget is independent of game days and number of commands. One
quarter of the budget follows the ordered intervals and three quarters follow
the total change in the morph values. A stationary curve uses evenly spaced
intervals. Extra samples within long waits evaluate from the previous state
without advancing the saved scenario.

The renderer interpolates **only** the displayed right-hand morphs and waits
for each SDK write before sending another. A slow host may skip intermediate
images. All commands still contribute to the final state. The endpoint uses
the full C++ result and restores paired framing. Measure after playback.
The editor sends both sets of sliders together at each endpoint on a host
that supports `previews.morphs.batch`.

### Inspect a result

Expand **Результат** for regional condition, nutrition, the last action and
the latest 20 events. Zero is the initial condition. A negative value means
decline below it. **Измерить форму** measures the vertices displaced relative
to the right NIF's rest geometry, in game units, for every shape. Reopening a
model or changing a result invalidates the old measurement.

The preview uses the selected NIF with browser-quantized TRI deltas. It does
not interpolate low and high weight meshes or model RaceMenu key composition,
SKSE events, animation, clothing collisions or physics. A changed vertex count
confirms deformation for that model. Other presets and garments require
their own checks.

## [Матрица](images/matrix.png)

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

A valid rule edit replays the last completed list from its original state.
Pending edits to the list require a new run. The profile beside the model
selector is for preview. **Профили тел в игре** sets `maleProfile` and
`femaleProfile` independently. The nutrition mode applies to both tabs
and goes into the exported settings.

### Save or restore work

Save **Результат → Сохранить отчёт JSON** to create
`EarnYourShape-workbench.json`. The report includes the configuration, source
identity, editable `interactionSequence`, expanded `scenario`, encoded LPST
state and optional measured geometry. `fromDay` and `toDay` distinguish the
start and end of each step. Normal reports retain the legacy `previewResult`
and `interactionReplay` aliases and up to 2048 trace entries. To fit the host
download budget the editor can remove duplicate fields, then shorten the
display trace to the last 20 entries (`traceTruncated`). The full command
stream is always retained. If the file still exceeds the host limit, copy
the text from **Импорт и отдельные файлы**.

Use the same panel to load JSON. The C++ codec reads 192-byte standard and 336-byte regional LPST states. It also
migrates legacy 176-byte states. Import checks replay against the encoded
state. The program never reconstructs steps from the display trace. Legacy
state-only reports use the decoded state as their anchor. Older daily plans
can be read as previously calculated results. A full configuration starts a
neutral simulation. A raw settings or profile file replays the last result
with that configuration change.

## Export to the native mod

1. Review **Профили тел в игре** and the nutrition mode.
2. Choose **Экспорт матрицы для мода · ZIP** and then the download button in
   MorphBench. Install `EarnYourShape-Matrix.zip` as a separate settings mod
   with a higher file priority than Earn Your Shape. Leave BodySlide enabled.
3. Restart Skyrim or use `ReloadConfiguration()`. To revert, disable the
   override and reload. A selection saved through SkyUI can still override
   its corresponding file setting.

The ZIP contains native settings and all supported body profiles. It includes
no meshes, TRI files, editor reports or game binaries.

```text
SKSE/Plugins/LivingPhysique/settings.json
SKSE/Plugins/LivingPhysique/profiles/<profile-id>.json
```

The host prepares one download at a time. For selective overrides or older
hosts without `exports.prepareZip`, download `settings.json` and individual
profile JSON from **Импорт и отдельные файлы**. The separate
`EarnYourShape-configuration.json` contains the entire editor catalogue.
Importing an individual profile replaces the matching ID or adds it to the
catalogue.

## Food, body reserve and activity energy

Nutrition starts off. Standalone simulates portions consumed and elapsed game
days. Survival requires an available enabled provider. Auto uses standalone
when Survival is known to be off. The manual sample supplies provider status,
normalized hunger and the stage-1 threshold for the duration of the list.
Only the in-game adapter reads Bethesda's globals. Unreadable data from an
enabled provider freezes the reserve.

For a comparison choose **Мышцы и жир** and append **Еда** with a count
of five after the default daily swim. Run again with and without the swim.
At default settings a ten-minute swim costs 0.48 portions on top of the
daily basal demand. Exercise can expend reserve after muscle growth reaches
its daily cap. Negative reserve projects depletion and positive reserve
projects fat. These values are game balance units, not fat percentages.

Standalone defaults require three abstract portions per game day and reach the
negative reserve endpoint after 14 days without food from neutral. The model counts
food items without inferring their nutritional content. Survival replaces basal
demand with its sampled hunger. The simulation estimates when surplus food can
increase the reserve from the low-hunger band. It cannot read Bethesda's private
Well Fed state. Check event order and delivery in the game separately. See
the [nutrition guide](../../../../earn-your-shape/docs/nutrition.md) for the
formulas, form identities and limitations.
