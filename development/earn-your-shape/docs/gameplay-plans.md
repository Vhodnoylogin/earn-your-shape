# Gameplay design notes after 0.4.0

[Goals and dates](../../../goals.md) are the plan. These are proposals, not shipped behaviour.

## Status and balance

Read one consistent snapshot on opening or refreshing the page. Show signed
condition relative to the original shape separately from daily effort divided
by its cap. A region can be weak and already at its daily cap. Show time to
decay, lack of recent training, low energy, provider unavailable and disabled
scope independently. Display reserve as a game scale, never as body fat
percentage. Use a bounded player history for the last day and show unknown
until a baseline exists. No per-frame menu polling or history for every NPC.

Apply named presets as multipliers over validated JSON, retain individual
region ratios and keep save-specific overrides separate. Balanced means
identity. Show effective values and provide reset per setting and per page.
Do not rewrite the user's matrix. Test a nonuniform matrix, a zero rate,
changed actor scope and a save made under a custom preset.

## VR and additional activities

Use a common action definition and different observations only where needed.
Measure the number of raw observations and accepted actions per trial.
Compare plain SE, plain VR and any optional interaction stack separately.
The [0.4.0 checks](../src/test/release/0.4.0.md) used virtual devices and an
API swim. They do not establish physical controller recognition.

| Trial | Positive evidence to seek | Negative control |
| --- | --- | --- |
| Combat | Confirmed strike by either hand, shield bash, successful block, arrow impact | Miss, idle overlap, repeated physics contacts from one strike |
| Movement | Walking, sprinting, sneaking, swimming, intentional jump and landing | Head bob, crouching in place, falling, teleport, mount and dismount |
| Work | Completed production cycle or confirmed improvement by the same actor | Menu open, cancelled job, buying ore, transferring logs |
| Food | One consumption in inventory or through a VR interaction mod | Grabbing, dropping, equipping without consumption, repeated callbacks |
| Targets | Deliberate impact or completed station repetition | Near miss, resting hand, spectator, interrupted animation |

First compare engine events against the calculated state. A virtual device
can verify scripted input where supported. Record physical trials separately.
Keep one authority per action. A second detector must correlate to the same
actor, action and target and avoid swallowing valid alternating strikes.
Do not infer exertion from headset speed. No mandatory VR interaction mod.

In the base SE master, WoodChoppingBlock (0007022E) and
WoodChoppingBlockSnow (000A91BF) use ResourceFurnitureScript.
Its AddToInventory animation event grants ResourceCount items. Count one
completed cycle, not each log. The similarly named COPY0000 uses a different
script. Confirm the station, actor and output. Test manual pickaxe mining
separately from furniture use. Distinguish crafting from tempering.
Use carried load relative to capacity with a cap and only during actual
movement. Mounted balance, if retained, must not generate walking or fast
travel credit. Unarmed and bash paths already feed combatActivity in 0.4.0.

## Practice targets and strength stations (design only)

SE Skyrim.esm has PracticeDummy01-03 and ArcheryTarget as STAT, and
CombatDummy01-03 as ACTI. Record type alone says nothing about delivery
of TESHitEvent. First compare the existing attacker's credit on one of each,
including a miss and an adjacent wall. If a valid hit already earns normal
training, use that path alone. Do not grant skill XP or require a living NPC.
If no reliable signal exists, prefer a dedicated optional target with a
verified impact event over edits to every vanilla reference.

For strength work, prototype a separate activator beside a training area,
for example a lifting station or push-up mat. An interaction starts an
exercise. Credit completed repetitions only, with normal regional quotas and
energy cost. Stop on combat, interruption, moving away or loading. Restore
control and never force the VR camera. Test a single optional placement
before proposing any world edits. No global Workout power.

### Repetition contract

A station has a single occupant. Bind a session to the actor, reference
and world generation on activation. One complete repetition goes from
rest to effort and back to rest. On SE use authored animation events.
For VR offer controller activation and an explicit return action with
a visible equipment animation. A future tracked interaction may replace
this input only if it reliably detects both end stops. Never move the
player's head, lock the camera or require a physical push-up.

Count once on return. Mark the session and repetition number consumed
before sending an activity. Ignore delayed or repeated completion events,
another actor's input and callbacks from a previous session. For a lift
use arms, shoulders and back, for a press use chest, arms and core.
Calibrate against ordinary gameplay before setting numerical weights.
A station uses a single completion signal, never a second hit award.
For a dummy choose either confirmed engine hits or a dedicated detector
per target, never both. Keep separate alternating strikes distinct.

Cancel on a new world, lost device tracking, lost actor, interruption,
combat or leaving the interaction area. Drop unfinished effort, free
the station and restore only controls changed by this interaction.
Do not resume a half-completed repetition after loading. A rejected
submission earns nothing and cannot be retried by a stale callback.

Acceptance in each edition requires one award for a completed cycle,
two for two cycles, none for half a cycle or repeated activation alone,
no extra award for duplicated callbacks and no stuck controls on cancel.
On VR repeat with both hands, loss of tracking and controller-only input.
This design introduces no new gameplay asset or dependency in 0.5.0.

## Automatic portions

A read-only scan of the base SE Skyrim.esm ALCH group found 76 food-flagged
non-poison records, including 13 without KWDA. 28 weighed 0.5. This is a
master-file sample, not the winning records of any mod list. FoodApple02
and FoodPotatoesBaked both weigh 0.1. FoodVegetableSoup and MS14WineAltoA
both weigh 0.5. FoodCheeseWedge02 weighs 0.25 and FoodCheeseWheel02A 2.

Start with the winning AlchemyItem and the existing IsFood gate. A potion
does not qualify just because it heals. Derive a continuous portion, without
FormID lists, translated names or a mandatory category. A starting curve for
simulation is clamp(sqrt(weight / 0.5), 0.25, 2). Use a neutral portion
for absent, nonpositive or nonfinite weight. Invalid data must not poison
the simulation. Multiply by the configured food portion. Recalibrate against
the existing three-portion maintenance day before choosing final constants.

Consider explicit hunger restoration if available and understood, then
bounded hints from known food keywords and immediate restoration effects.
Never treat price, rarity, long buff duration or magic strength as calories.
An unknown keyword has no adjustment. A food-flagged new category thus works
without an update. An item scripted entirely outside consumption needs a
separate signal. No inference of exact protein or calorie values.
When Survival supplies hunger, do not apply a second hunger model.
Compare identical numerical inputs across native and MorphBench simulation.

## Later design studies

- Digestion. Add portions to a bounded pending pool, not directly to fat.
  Transfer gradually in game time, meet expenditure first and store surplus.
  Compare one eight-hour jump with eight one-hour steps including depletion,
  a meal in the middle and save/load. Do not digest external hunger twice.
- Recovery. Keep pending training per region. Sleep converts a limited share
  to condition, ordinary waiting less. Cap effort at intake and avoid a
  second gain at recovery. Check interrupted sleep, poor nutrition and travel.
- NPCs. Compare the baseline with optional maintenance for known actors only.
  Start with observed repeated work, then consider class or faction hints.
  Apply at most a bounded reduction of inactivity on return. Never create
  unseen meals, award free growth, process absent actors each frame or
  overlap observed intervals. Unknown jobs keep baseline behaviour. Test
  dismissed followers, disabled scopes, transformations and a long absence.
