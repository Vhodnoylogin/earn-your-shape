# First actor integration game check

This is an offline plan. A live check needs its own authorized, disposable
test profile and the shared launch queue.

Use [test_EYS_ActorIntegration.zip](../../src/test/scenes/README.md). It has two
persistent humanoid actors and a bounded startup quest. The quest invokes
`SubmitActivityFor(trained, "smithing", 100.0)` once after readiness, observes
cached condition, and traces control/player invariance. It must report refusal,
missing readiness or timeout explicitly. Merely starting Skyrim/entering QASmoke
is preparation, not a factual mod-test checkpoint.

Compute the numerical expectations with the native CLI in a fresh directory.

```text
python development/earn-your-shape/src/test/python/actor-integration-oracle.py --native <built-workbench-cli.exe> --output-dir <external-stage>
```

The only generated file, `oracle.json`, is an external report. The fixture
uses ordinary non-teammate NPCs. The diagnostic configuration enables
`player` and `otherNPCs`, disables `companions` and nutrition, and uses
the distributed matrices, rates and profiles. Both fixtures are male, so the expected
profile is the configured HIMBO. The native CLI computes neutral and one-submission
results. The arbitrary zero oracle day is valid only for a fresh game/fixture
that remains within initial regional grace; use a fresh pinned fixture/save and
do not replay the quest's action on a previously trained actor.

Install EYS and each dependency separately from its original archive. Record
the scene ZIP hash, active providers for the settings, profiles, body, TRI,
SKSE and RaceMenu, and the reference/base IDs from the actual load order.
Keep all diagnostic options outside the scene. Runs with overrides cannot
qualify the release installer.

Independent existing subject semantics can read actual SKEE key storage:

```json
{
  "operation": "world.read",
  "request": {
    "quantity": "body-morph-storage",
    "actor": {"reference": "<actual reference FormID>", "base": "<actual base FormID>"},
    "morph": "ArmsBiceps",
    "key": "LivingPhysique.Morphs"
  },
  "timeout": 20,
  "assert": [{"field": "morph.value", "min": "<native oracle minus tolerance>"}]
}
```

This is an illustrative fragment, not a valid ready order: substitute actual
installed identities and numeric bounds, and verify the exact actor/SKEE mapping
has factual platform qualification. Prefer a pair of lower/upper reads for each
selected coefficient. Verify trained arms/shoulders/back/core, neutral chest/legs,
control neutral coefficients, and unchanged ActorBase weight through a qualified
observation. Inspect native and Papyrus traces and owned/unrelated key behavior.

For a save/load check, record both actors' `LivingPhysique.Morphs` values and a
distinct nonzero foreign contribution before saving. Use a persistent foreign
namespace or the actual fixture ESP name. After loading, read the same actors
and keys and check the values again. Include a migration case with the old
`LivingPhysique.esp` key and an obsolete morph. A forced projection must remove
both legacy entries while preserving the foreign contribution.

The first factual subject boundary must be the observed LPh response (not merely
world readiness). Collect all expected checks, logs, before/after SKEE values,
actual identities and profile/save restoration evidence. Missing provider
capability is a tooling preparation finding; never replace it with a quest's own
claimed pass. This first case qualifies neither real crafting event detection,
rendered anatomy/outfits, other runtimes, nor scope switching/save separation.

See [the fresh actor scope matrix](actor-scope-matrix.md) for independent
engine role and LP admission observations for all eight switch combinations.
