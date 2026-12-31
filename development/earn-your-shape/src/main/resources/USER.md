# Earn Your Shape 0.5.0

Earn Your Shape changes your character's shape through exercise, rest and
optional nutrition. Running trains the legs most. Melee hits build the upper
body. Swimming works all six regions. Changes are visual. Your stats and the
actor's base weight stay the same.

## Requirements

Use the same **EarnYourShape-0.5.0-SE.zip** for Windows x64 SE/AE and VR.
Pick **one** column for your game. Match plugins to the installed executable.

| Component | Special Edition / Anniversary Edition | Skyrim VR |
| --- | --- | --- |
| Script extender | [SKSE64](https://skse.silverlock.org/) | [SKSEVR](https://skse.silverlock.org/) |
| Address database | [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) | [VR Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/58101) |
| BodyMorph | [RaceMenu](https://www.nexusmods.com/skyrimspecialedition/mods/19080) | [RaceMenu assets and scripts](https://www.nexusmods.com/skyrimspecialedition/mods/19080) with [RaceMenu VR](https://www.nexusmods.com/skyrimspecialedition/mods/156898) |
| Optional configuration menu | [SkyUI](https://www.nexusmods.com/skyrimspecialedition/mods/12604) | [SkyUI VR](https://www.nexusmods.com/skyrimspecialedition/mods/91535) with [Skyrim VR Tools](https://www.nexusmods.com/skyrimspecialedition/mods/27782) |

- Install the [Microsoft Visual C++ runtime for x64](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist).
  Enable BodyMorph. On VR, use `skeevr.dll` and keep `skee64.dll` out of the active setup.
- Choose the bodies you use and install their own requirements.
  Use [HIMBO](https://www.nexusmods.com/skyrimspecialedition/mods/46311) for men.
  The female profiles cover [CBBE](https://www.nexusmods.com/skyrimspecialedition/mods/198),
  [CBBE 3BA](https://www.nexusmods.com/skyrimspecialedition/mods/30174) and
  [BHUNP](https://www.nexusmods.com/skyrimspecialedition/mods/31126).
  Install [XPMSSE](https://www.nexusmods.com/skyrimspecialedition/mods/1988) if required by your setup.
- Use [BodySlide](https://www.nexusmods.com/skyrimspecialedition/mods/201) with
  **Build Morphs** when the body or outfits lack matching NIF and TRI files.
  Body and clothing assets are supplied by their respective mods.
- Only the Survival option needs Bethesda's **Survival Mode** enabled.
  Choose **Muscle and body fat** for nutrition without it, including in VR.
  OBody, CLAW and MorphBench are optional.

## Updating from 0.3.x

Replace the previous installation and keep your SkyUI menu choice. The
optional `LivingPhysiqueMCM.esp` retains the Form 44 header introduced
in 0.3.1. The **No menu** option still installs no ESP.
The four body profiles are unchanged from 0.3.1. Keep your existing
BodySlide output. This update does not require rebuilding bodies or outfits.

## Updating from Living Physique

Earn Your Shape is the same mod under a new name. Keep the matching
save and SKSE co-save together. Back up your custom settings and profiles.
Install only one copy. The plugin, Papyrus API, optional ESP, settings folder
and RaceMenu key keep their original technical names. Reuse your menu choice
when continuing a save that already has the menu.

## Install with MO2 or Vortex

1. Back up your saves and matching SKSE co-saves. Install the requirements
   above. The original 32-bit Skyrim is unsupported.
2. Keep each NIF and its matching TRI together in the winning mod. Check
   the body and outfits for your preset. Vanilla bodies and plain UNP
   Renewal have no supported profile.
3. Open **EarnYourShape-0.5.0-SE.zip** in the mod manager. The installer sets an
   initial mode. Keep the recommended SkyUI menu to change all three settings in game. To use it,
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
shape. Waiting and sleeping advance game time without granting exercise.
This system models condition, independent of character age.

In **General → Fast travel inactivity**, choose how much of a player's
journey counts as inactivity. The options are **0%, 25% (default), 50%**
and **100%**. A 12-hour trip at 25% counts as three hours of inactivity.
Hunger still advances for all 12 hours. Without SkyUI, set
`travelInactivityPercent` in `settings.json`.

Fast travel on foot also gives light exercise to the legs and core on
arrival. Each game hour counts as ten seconds of regular walking, up to
six minutes per trip. Normal daily limits apply. Riding gives no walking
exercise.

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

All three menu choices belong to the save. Use SkyUI's default action on one
selector to restore that setting from the last loaded file. A successful
`ReloadConfiguration()` reloads the file and resets all three selectors
and the full Balance page, including Custom.

Standalone starts with three portions per day for maintenance, before
exercise. Foods from any plugin use the final item weight. At default settings
a weight of 0.5 gives one portion and 2 gives two. The multiplier is the
square root of twice the weight, limited to 0.25 to 2. Missing or invalid
weights default to one. Food with Skyrim's ITMPotionUse sound gets 30%
of that amount as a drink estimate. Custom sounds get no reduction.
The result scales foodPortion up to maxMeal. Scripted items that bypass
the food equip event need integration.
Ordinary potions do not count. Activity still spends energy after reaching a
daily training limit. A negative reserve gives a leaner appearance. At rest
with the defaults, more than 2.1 days without food starts to slow muscle gain
and costs muscle even if you keep training. When the reserve reaches its
minimum, gains stop. Eating replenishes the reserve. Rebuilding lost muscle
still takes exercise. A surplus adds body fat and softens definition.
Portions are game balance estimates. Disabled or unavailable nutrition hides its visual contribution
and retains the reserve.

Turn on Bethesda Survival Mode separately before selecting its hunger option.
Earn Your Shape reads official hunger without writing to it. This replaces
standalone maintenance. Only food eaten below the first hunger stage adds
reserves. With Survival switched off or unreadable, nutrition pauses. The
JSON-only `auto` mode prefers active Survival and otherwise uses standalone.
An active but unreadable provider suspends nutrition. For NPCs, `auto` uses
standalone and `survival` is unavailable. Third-party survival overhauls have
no automatic integration.

## Condition and Balance

Open Condition to read one player snapshot. Form and reserve run from -100 to
+100 relative to the starting shape. The second number is the change in points
over one game day, using the nearest sample within 15 game minutes. These are
game scales, not body-fat percentages. A dash pair means the session has no
matching sample or no observed training yet. Loading a save clears this recent
history. The actual condition, reserve and grace clocks are saved. Load resets
at midnight. Exercise at the daily cap still refreshes the grace period.
The nutrition factor applies alongside each region's growth limit.

Balance scales the installed settings without changing files. Slow halves and
Fast multiplies by 1.5 the gain and loss rates for muscles and reserve.
Balanced restores the installed rates. Custom recalls saved sliders. Editing
a named preset starts a new custom set from its current values. Each slider
runs from 0 to 200 percent. Default on a slider restores that multiplier to
100 percent. Reset all also clears the remembered custom set.

Player and NPC rates scale both muscle gain and loss. Grace and daily cap
scale the time before decay and the daily load allowance. Reserve gain scales
food storage, reserve loss scales passive depletion, exercise cost scales
activity expenditure, and hunger impact scales the penalty to muscle gain
and the extra muscle loss during a deficit. Survival still owns its hunger.
The standalone MorphBench simulation uses the installed baseline without
reading game saves.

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

