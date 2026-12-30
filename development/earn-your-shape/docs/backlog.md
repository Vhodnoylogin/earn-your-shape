# Earn Your Shape backlog

## 0.4.0 · Gameplay

Review on 30 December 2026 covered all nine [Nexus comments](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts),
the [Nexus bug list](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=bugs)
and [GitHub issues](https://github.com/Vhodnoylogin/earn-your-shape/issues).
Neither tracker listed a bug. One discussion concerns travel and another
asks about two independent hunger providers. Body profile changes and new
BodySlide projects are outside this release.

### Fast travel and muscle loss

**In development.** [Krou705’s question on Nexus](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182826138)
concerns muscle loss on long trips. In 0.3.1, elapsed game time counts towards
inactivity and fast travel grants no walking credit. This follows from the
[simulation rules](activity-matrix.md#native-game-clock). An in-game fast travel
test is still pending.

- Add a SkyUI MCM setting for the share of travel time that counts towards
  muscle inactivity. Offer **0%, 25%, 50% and 100%**, with **25%** as the default.
  Keep the game clock, hunger and the existing grace period independent of this setting.
- Treat a journey on foot as light training. Use the existing
  [walking weights](activity-matrix.md#activity-to-region-matrix) so walking
  helps preserve the legs and, to a lesser extent, the core. Respect daily
  training limits and avoid counting the same movement twice.
- Riding applies the chosen time factor without walking credit. Capture the
  mount at departure so an automatic dismount at arrival cannot train the legs.

**Balance to verify.** Compare the same trip with and without walking credit.
With the default setting, 48 game hours contribute 12 hours towards inactivity
before applying the grace period. Check that walking reduces loss in the
affected regions without granting an entire day's workout on a short trip.
Waiting, sleeping and scripted teleports must not earn walking credit.

### Read hunger from other survival mods

[Domek97 asked about SunHelm and iNeed](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182792742).
Standalone nutrition can run independently, so its reserve may disagree with
the other mod. Direct detection remains open for both. These are requests
to investigate, with no compatibility claim or delivery date.

- **SunHelm** — identify a supported hunger reading and the threshold for a
  well-fed player. Check meals, hunger progression and save/load in isolation.
- **iNeed** — identify the supported versions and hunger scale independently.
  Verify how disabling the provider and reloading a save affect the reading.

For either provider, avoid duplicate hunger drain and preserve the source
mod's state. A related design idea is to show the active hunger source in
SkyUI so players can tell whether EYS is running its own model. This is
an internal proposal.

### Already addressed

- [MO2 warning about the optional ESP](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182785851)
  was [fixed in 0.3.1](../src/test/release/0.3.1.md). The header uses Form 44.
- [Survival Mode Improved SKSE](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182798058)
  already works through Bethesda's hunger globals in the
  [tested SE combination with SMI 1.7.1](../src/test/release/0.3.1.md#survival-mode-improved-skse-171).
- Internal testing exposed a missed first NPC meal after a mode change.
  The fix is included in the 0.4.0 branch. See the [test history](../src/test/release/0.4.0.md).
