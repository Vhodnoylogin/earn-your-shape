# Bounded live mechanics preparation

`development/earn-your-shape/src/test/python/prepare_live_acceptance.py` generates three independent scenarios
for the current two disabled, persistent male regression actors. It reads an
explicit existing scenario as the immutable save/cell template, validates the
save identities, and writes three plans, their numerical expectations and a
summary of required settings. No product files are staged. Use the shared
launch queue and a fresh load of that fixture for each authorized session.
Each case is bounded to five minutes.

The scene is the standalone CLAW regression archive containing only
`test_CLAWLPRegression.esp`. These plans use the two initially disabled references.
Keep the [EYS startup quest](../actor-integration/README.md) out of this profile.
The historical defaults are references `0x0D000900` and `0x0D000901`, bases
`0x0D000800` and `0x0D000801`. Pass `--references` and `--bases` for the actual
load order. The native world observer checks exact disabled
reference/base identity before Enable. The platform actor domain then checks its
enabled incarnation, sex and loaded model; it cannot identify a disabled actor.
The operator must verify the exact fixture, installed DLL/PEX/body identities,
DevBench Papyrus contract and restored environment before a run. Schema
validation of a generated plan establishes structure rather than live capability.
Public LP/Actor reads use one bounded eight-second settlement followed by one
assertion. The current executor's restricted Papyrus polling list stays intact.

Example preparation from the native repository root

```text
python development/earn-your-shape/src/test/python/prepare_live_acceptance.py --template <current-owned-scenario.json> --output <fresh-workspace-Builds-directory>
```

The generated JSON is for the runner and reviewer. Install EYS and its
dependencies separately from their original archives. The private diagnostic
assumptions in `preparation.json` require player=false, companions=false and
otherNPCs=true. Both actors are ordinary NPCs. Nutrition is off except in the
standalone food case. Any required non-default settings belong to the isolated
subject configuration outside the scene. These overrides do not qualify a
release. Retain the stock profiles and activity mappings.

## Actual combat capture

Two frozen fresh actors are enabled. The attacker receives AI/movement control
and starts combat against a restrained, high-health target. Acceptance requires
actual combat state, actual target health loss, positive attacker arm condition
and its real owned ArmsBiceps value. The target must receive no arm training from
an unblocked incoming hit. The plan does not inject a combat activity through the
LP API. The actual equipped weapon is retained as an observation. Actor AI and
combat are stopped before final reads. Failure to produce a real damaging hit is
unavailable event-delivery evidence, never a numerical pass.

This case does not distinguish normal from power attacks or qualify archery,
bashes, incoming blocks or spell exclusions. Those require controlled event
sources and independent hit provenance.

For a separate stock player case with one ordinary weapon attack, actual
health loss, standalone reserve expenditure, reload and elapsed idle, use
[player activity and idle checkpoints](../../../../docs/testing/player-activity-checkpoints.md).

## Eligibility and scripted displacement

The plan checks rejection of a missing actor and the disabled player scope. A
restrained actor is moved by script and must receive no core/leg credit. A second
human receives one real LP integration action. After its temporary transformation
the API can queue a receipt, while game-thread eligibility must discard the
ineligible action without changing stored condition or human SKEE source.

This is a scripted-movement and nonhuman-form control. It does not qualify
mounted, airborne, menu-paused movement or actual streaming/deletion.

## Nutrition, caps and food classification

Standalone nutrition uses stock rates. Two explicit smithing actions of 10,000
units exhaust the stock regional daily cap. The second must leave arm condition
at the cap while continuing reserve expenditure. Expected condition, reserve and
morph values come from the actual compiled native workbench using the generated
configuration. The game calendar is frozen, so no idle drift is fabricated.

One actual NPC `Actor.EquipItem` consumes a red apple and must add exactly one
configured food portion. A consumed healing potion must add no reserve credit.
Both consumption stages require the item to leave inventory. The independent
control actor's reserve remains zero. There is no public LP feed API, so this
case deliberately exercises the actual game equip/food adapter.

Source inspection of the installed Skyrim.esm ALCH records on 2026-11-11 gave

| Form | EDID | ENIT flags | Food |
| --- | --- | --- | --- |
| `0x00064B2E` | `FoodApple` | `0x00000003` | Yes |
| `0x0003EADD` | `RestoreHealth01` | `0x00000000` | No |

The CommonLib AlchemyItem contract defines food as bit 1 with poison excluded.
No original game assets are copied into this fixture. Other overrides may change
these records, so the operator must retain effective game inputs. This case does
not qualify paused player inventory delivery, Bethesda Survival timing, scripted
werewolf feeding or per-item nutritional values.

## Evidence

Generated `preparation.json` records exact template, native oracle and stock
settings and profile hashes, required options, case bounds and preflight work.
`compiled-oracles.json` contains the C++ responses. Retain the observed API
returns, SKEE values, actual combat/item outcomes and restoration result in the
test summary. Discard transient logs after successful restoration.
