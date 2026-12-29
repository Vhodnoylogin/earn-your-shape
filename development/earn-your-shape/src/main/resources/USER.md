# Earn Your Shape 0.3.0

Earn Your Shape changes your character's shape through exercise, rest and
optional nutrition. Running trains the legs most. Melee hits build the upper
body. Swimming works all six regions. Changes are visual. Your stats and the
actor's base weight stay the same.

## Updating from Living Physique

Earn Your Shape is the same mod under a new name. Keep the matching
save and SKSE co-save together. Back up your custom settings and profiles.
Install only one copy. The plugin, Papyrus API, optional ESP, settings folder
and RaceMenu key keep their original technical names. Reuse your menu choice
when continuing a save that already has the menu.

## Install with MO2 or Vortex

1. Back up your saves, including their matching SKSE co-saves. Install SKSE,
   Address Library, RaceMenu with BodyMorph enabled and the Microsoft Visual
   C++ x64 runtime for your Skyrim installation. Match every SKSE plugin to
   your game version. The release test target is Skyrim SE 1.7.104 on Windows.
   Original 32-bit Skyrim is unsupported.
2. Install the body you use and its requirements. In BodySlide enable **Build
   Morphs** and build the body and outfits for your preset. Keep the generated
   NIF and matching TRI together in the winning mod. Earn Your Shape supplies
   profiles for HIMBO, CBBE, CBBE 3BA and BHUNP. Vanilla bodies and plain UNP
   Renewal have no supported profile.
3. Open **EarnYourShape-0.3.0-SE.zip** in the mod manager. The installer sets an
   initial mode. Keep the recommended SkyUI menu to change both options in game. To use it,
   enable the regular `LivingPhysiqueMCM.esp` after SkyUI. With **No menu** the
   installer skips the ESP and menu script. Keep the menu if your existing save
   already uses it. Replace any older installation in full. CLAW and MorphBench are optional and run independently.
4. Edit `SKSE/Plugins/LivingPhysique/settings.json` in your mod. Use `himbo`
   for `maleProfile`. Set `femaleProfile` to `3ba` (default), `cbbe` or `bhunp`
   to match your installed body. These are global selections by sex. For custom
   settings, put the edited JSON in a higher-priority mod so it survives updates.
5. Start Skyrim through SKSE. Use a third-person view and compare the same
   clothing and pose after several game days of activity. Effects start small.
   There is no instant muscle slider or stat bonus.

## What changes

Walking, running, sprinting, sneaking and swimming count real seconds of
observed movement. Successful melee and archery hits and blocked incoming
hits add training. Skill, armour and carried weight do not multiply it.
The six regions are arms, shoulders, chest, core, back and legs. Each has a
daily load limit of 1 by default. After the last positive activity each region
has one game day of grace. Longer inactivity can lower it below the starting
shape. Waiting, sleeping and fast travel advance game time without granting
exercise. This system models condition, independent of character age.

In **General → Applies to**, choose **Player only**, **Player and followers**
or **Player and all NPCs**. The last option includes followers. Every actor
trains independently. Excluding one pauses their progress and clears only
this mod's RaceMenu contribution. A custom JSON combination appears as
**Custom (settings.json)** until you select a preset.

The `actors` switches `player`, `companions` and `otherNPCs` are independent.
Initially only `player` is on. Companions are eligible living humanoids marked
as player teammates by the game or a follower mod. Other eligible NPCs belong
to `otherNPCs`. Legacy `allNPCs: true` enables both groups when `otherNPCs` is
absent. NPCs are discovered among loaded high-process actors. Each keeps
individual progress and quotas across cells. An unloaded actor can lose form
over time. No unseen exercise or meals are invented.

## Nutrition and SkyUI

Open **Mod
Configuration → Earn Your Shape → General → Mode** after SkyUI registers it.

| Choice | JSON mode | Effect |
| --- | --- | --- |
| Muscle only | `off` | Exercise builds muscle and inactivity reduces it. Food has no effect. |
| Muscle and body fat | `standalone` | Food replenishes reserves. Time and exercise spend them. |
| Muscle and body fat (Survival) | `survival` | Official Survival Mode controls the player's hunger. |

Both menu choices belong to the save. Use SkyUI's default action on one
selector to restore that setting from the last loaded file. A successful
`ReloadConfiguration()` reloads the file and resets both selectors.

Standalone starts with three portions per day for maintenance, before
exercise. Ordinary food adds one abstract portion per consumption event.
Ordinary potions do not count. Activity still spends energy after reaching a
daily training limit. A negative reserve gives a leaner appearance. At rest
with the defaults, more than 2.1 days without food starts to slow muscle gain
and costs muscle even if you keep training. When the reserve reaches its
minimum, gains stop. Eating replenishes the reserve. Rebuilding lost muscle
still takes exercise. A surplus adds body fat and softens definition.
Portions are game balance values, independent
of food type. Disabled or unavailable nutrition hides its visual contribution
and retains the reserve.

Turn on Bethesda Survival Mode separately before selecting its hunger option.
Earn Your Shape reads official hunger without writing to it. This replaces
standalone maintenance. Only food eaten below the first hunger stage adds
reserves. With Survival switched off or unreadable, nutrition pauses. The
JSON-only `auto` mode prefers active Survival and otherwise uses standalone.
An active but unreadable provider suspends nutrition. For NPCs, `auto` uses
standalone and `survival` is unavailable. Third-party survival overhauls have
no automatic integration.

## If the shape does not change

- Check `LivingPhysique.log` in the SKSE log folder. Look for `RaceMenu
  BodyMorph v4/v5 connected` and `Deferred simulation ready`. If the first
  line is absent, check the runtime versions and the winning RaceMenu files.
- If only some outfits respond, check their BodySlide build, TRI references
  and mod priority. A first-person mesh may differ from the third-person body.
  Different presets and outfits can produce different shapes or clipping.
- Check `enabled`, the actor switches and the exact profile names. Invalid
  JSON is reported in the log. The contribution uses the RaceMenu key
  `LivingPhysique.Morphs`. Other keys remain separate. RaceMenu aggregation
  settings influence the combined shape.
- Allow time for sampling, calculation and application while unpaused.
  The default `tickSeconds` is 1 for the player and known companions.
  `npcIntervalSeconds` is 15. A below-normal-priority worker uses
  `computeDelaySeconds` of 2. `morphIntervalSeconds` is 5. The fair queue
  applies up to `maxApplyPerTick` (2) with `applyBudgetMilliseconds` (1).
  `captureActorsPerTick` and `captureBudgetMilliseconds` limit sampling.
  A single engine refresh can exceed the budget.

## Saves and switching profiles

Back up the save and co-save before upgrading or removing mods. Keep a copy
of custom JSON. Replace the old distribution as a unit and merge changes into
the new defaults. To clear this mod's visual contribution, set `enabled` to
`false`, load the save with the plugin still installed and let the affected
actors load. Check the result before making a separate save. Disabling an actor
scope works the same way. Tracked condition is retained, and re-enabling a scope
excludes the disabled interval. Avoid removing an active quest plugin mid-save.

A tracked humanoid temporarily in a nonhumanoid form pauses training and keeps
human morph contributions available to consumers such as CLAW. Returning to
a supported form resumes the saved condition and excludes the transformed
interval, including across save/load. Disabled scopes, death and an unsupported
selected profile clear Earn Your Shape's contributions.

## Optional MorphBench editor

Load the editor ZIP into MorphBench and select a compatible mesh with TRI
morphs. In **Simulation** (**Симуляция**), add actions with **+**, set the quantities and use
pauses to advance game time. Select **Run simulation** (**Запуск симуляции**) to compare the original
body on the left with the simulated body on the right.

Use **Matrix** (**Матрица**) to edit the activity and morph matrices, regional rates and
nutrition rules. Check the nutrition mode and the in-game body profiles, then use
**Экспорт матрицы для мода · ZIP** and download the prepared file in MorphBench.
Install `EarnYourShape-Matrix.zip` as a separate higher-priority mod. It supplies
`SKSE/Plugins/LivingPhysique/settings.json` and the supported JSON profiles in
`profiles/`. Keep your BodySlide output enabled. Disable the override to revert.
Restart Skyrim or call `ReloadConfiguration()`. The separate simulation report
can be reloaded into the editor. Keep it out of the game data folder.

## Integration API

The Papyrus API is included with every choice. Integrations may call
LivingPhysique.SubmitActivity("smithing", 1.0) per actual craft, or define another
activity in settings. Smithing has no automatic detector in this version.
Use SubmitActivityFor(actor, "smithing", 1.0) for an actual NPC action.
GetConditionFor(actor, region), GetNutritionReserveFor(actor) and
GetNutritionSourceFor(actor) read its last calculated state. HasStateFor(actor)
distinguishes an untracked actor from neutral condition. None is rejected.
Actor switches still govern eligibility. Integrations never enable a group.
Actual integration actions may be reported from paused crafting menus.
Submit only actions not already captured by the movement/hit adapters to avoid
double credit. When the calculation queue fills up, events wait for space.
The defender and attacker receive credit for a blocked hit together, once.
ReloadConfiguration() re-reads validated JSON. Consult LivingPhysique.log for
errors. GetCondition(region) returns -1..1 for the six regions in the order arms,
shoulders, chest, core, back, legs. GetNutritionReserve() returns -1..1 and
GetNutritionSource() reports the selected source. IsReady() indicates an
initialized session. Queries return the last calculated snapshot. Queued actions
may not appear yet. Settings reload is atomic. If a bounded selection barrier is
refused, the old settings remain active and the log explains the refusal.

