# Optional SkyUI menu

SkyUI lists the mod as **Earn Your Shape**. The script sets ModName on
initialization and again before SkyUI handles a reload. The quest, plugin
filename, form ID and script name are stable across the change of title.

LivingPhysiqueMCM is an optional regular ESP and authored PEX component. It has
one start-game-enabled quest, one vanilla player alias using SkyUI's existing
SKI_PlayerLoadGameAlias and a General page with three separate selectors.

Both TES4 and QUST use record version 44. MO2 checks the little-endian
version at byte 20 of the TES4 header. The HEDR value (1.71) is a separate
field. Version 0.3.0 had a TES4 version of 39 even though the quest was
already at 44. The 0.3.1 generator sets FormVersion to 44 and packaging
rejects a stale header. The quest retains its original FormID.

**Mode** selects how nutrition works.

1. Muscle only (`off`).
2. Muscle and body fat (`standalone`).
3. Muscle and body fat (Survival) (`survival`).

**Applies to** selects whose own activity and meals affect their body.

| Index | Label | Player | Current teammates | Other eligible NPCs |
| --- | --- | --- | --- | --- |
| 0 | Player only | Yes | No | No |
| 1 | Player and followers | Yes | Yes | No |
| 2 | Player and all NPCs | Yes | Yes | Yes |

The game supplies teammate status through `IsPlayerTeammate()`. Each actor
has separate condition, quotas and reserve. Discovery still uses loaded
high-process actors, supported bodies and the existing scheduling limits.
Losing eligibility pauses progress and clears the mod's RaceMenu contribution.
Returning to the selected group resumes that actor's saved progress.

**Fast travel inactivity** selects the fraction of a player's journey
that counts towards muscle inactivity. Choose 0%, 25%, 50% or 100%.
The initial value comes from `travelInactivityPercent` in `settings.json`
(default 25). The choice persists in the current save. Reset restores
the configured value. [Travel rules](activity-matrix.md#native-game-clock)
explain walking, mounted travel and hunger.

The native DLL and JSON
configuration work without SkyUI or this component. The menu component requires
SkyUI's runtime scripts; leave its ESP disabled when SkyUI is absent. Its plugin
has only Skyrim.esm as a master and no ESM/ESL flag. No VR ESL support dependency
is introduced. Compilation and record checks do not qualify an SE/AE/VR menu.

The FOMOD recommends SkyUI and still allows a no-menu installation. An
initial mode only seeds a save. See the [two-selector checks](../src/test/release/actor-scope.md), the previous
[SE checks](../src/test/release/0.3.0.md) and the [0.2.0 report](release-0.2.0.md).
The following run describes the earlier November pair.

The MCM03 component and native03 DLL passed the scoped SE1.7.104 user
flow in `20261113-020609-c8ae6d`: natural widget registration, real choices
0, 1, 2, 1 with applied native values and visible labels, then confirmed choice 1
save, native mode 0, owned load and restored native mode 1/visible label without
reselection. Cleanup restored mode 0 and the owned game exited normally. Earlier failed test
attempts remain failed. This is menu/persistence evidence, not active Survival
hunger timing, physiological balance, or AE/VR acceptance. See
[release readiness](release-readiness-20261111.md) for the private package pins.

## Save and reset

A menu selection is local to the current save. Default on any selector
restores just that field from the last successfully loaded file. Explicit
`ReloadConfiguration()` reads the file again and resets all three selectors.
LPFT stores the travel rate as a single percentage byte, including an
explicit zero. If absent, the configured value applies. Invalid rates,
duplicate records and unsupported versions fail the same validation as LPSC.
The new LPSC record stores one byte (0, 1 or 2, version 1). Without LPSC
the installed actor flags apply, including on older saves. A custom combination
displays **Custom (settings.json)** and reads as 3. Opening the list leaves it
intact. An invalid, repeated or unsupported LPSC follows the existing corrupt
co-save handling. The LPAS numerical state and older LPNM format are unchanged.

The native DLL stores an applied nutrition choice in the per-save LPNM record.
It applies that mode before the first safe game task admits observations or
advances restored actor state. A new game uses the current JSON configuration.
Successful JSON reload clears the choice and stores file authority for future
loads. Settings without a saved override come from JSON. A failed reload preserves the
applied mode and its authority.

The menu still reads the applied mode after an ordinary selection and displays
the result. Its old confirmed value and sentinel remain available for migration.
OnGameReload queues a separate legacy restoration request, which the native game
task accepts only in the same world and while the loaded save has no native
mode record. Saving such a world before migration preserves the record's absence.
An explicit native selection or successful file reload supersedes a pending
legacy request. Stale confirmations are invalidated on another request or load.
Page refresh occurs only while the menu is open.
Legacy JSON auto remains accepted and API-readable as 3. Its label is Automatic.
The three-choice list only highlights its current effective source until the
user makes a selection. Automatic is not a fourth menu option.

GetNutritionMode reads the mutex-protected current configuration. SetNutritionMode
accepts only 0..2, returns queue admission without waiting, and captures the
current session epoch. Its game task checks the epoch, copies the immutable
configuration, changes only nutrition.mode, then reuses the existing configuration
replacement, time boundary and projection token path. An equal explicit choice
records its authority without adding a time boundary. JSON reload
uses that same existing replacement body. Earlier accepted actions retain their
rules, and old result tokens cannot publish against the new configuration.
Actor and travel selection use the same replacement path, including the batch admission
boundary. A true setter result means queued. Read back the applied values
through GetActorScope, GetTravelInactivityPercent and GetNutritionMode.
No VM thread accesses actors or SKEE.

Fitness continues under the existing enabled/actor selection rules. Off hides
nutrition contributions and preserves reserve. Standalone selects only LP's
reserve balance. Survival selects only the verified official hunger adapter and
does not silently fall back, change Bethesda's mode, or write its globals. The
four existing local form IDs/editor IDs, normalization, held-sample timing,
food-surplus approximation and exercise reserve cost are unchanged; see
[nutrition.md](nutrition.md). The selector adds no second hunger simulation.

Build the optional component with the existing build.py mcm command. Supply
external papyrusCompiler/papyrusFlags/imports, skyuiHeaders and spriggit in ignored
build.local.json. The two SkyUI public interface files are hash-pinned in
development/earn-your-shape/src/main/dependencies/skyui-mcm-sdk.json to official source revision
835428728e2305865e220fdfc99d791434955eb1. They are external compile-time interfaces,
not copied implementation or redistributed files. Official primary sources:
[MCM API](https://github.com/schlangster/skyui/wiki/MCM-API-Reference),
[public interfaces](https://github.com/schlangster/skyui/tree/835428728e2305865e220fdfc99d791434955eb1/dist/Data/Scripts/Headers),
[reload alias](https://github.com/schlangster/skyui/blob/835428728e2305865e220fdfc99d791434955eb1/dist/Data/Scripts/Source/SKI_PlayerLoadGameAlias.psc).

```text
python development/earn-your-shape/tools/build.py mcm --build-dir <external-build>
```

This emits mcm/LivingPhysiqueMCM.esp and mcm/Scripts/LivingPhysique.pex plus
LivingPhysiqueMCM.pex, without installing or launching anything. Spriggit0.41
builds the source-authored YAML records. Existing core-only Papyrus compilation
does not require SkyUI interfaces. To include all three matching files,
use `package.py --mcm-dir <external-build>/mcm`. The No menu selection installs only the LP API script. No SkyUI
PEX, interface header, source PSC, compiler or plugin record source is packaged.
