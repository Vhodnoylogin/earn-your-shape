# Earn Your Shape backlog

## 0.4.0 · Gameplay

Review on 30 December 2026 covered all nine [Nexus comments](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts),
the [Nexus bug list](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=bugs)
and [GitHub issues](https://github.com/Vhodnoylogin/earn-your-shape/issues).
Neither tracker listed a bug. One discussion concerns travel and another
asks about two independent hunger providers. Body profile changes and new
BodySlide projects are outside this release.

### Fast travel and muscle loss

**Implemented for 0.4.0.** [Krou705’s question on Nexus](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182826138)
concerns muscle loss on long trips. In 0.3.1, elapsed game time counts towards
inactivity and fast travel grants no walking credit.
The [new rules](activity-matrix.md#native-game-clock)
allow 0%, 25% (default), 50% or 100% of the trip to count towards inactivity.
A journey on foot gives the legs and core light exercise. Riding gives
no walking credit. The [SE, VR and MorphBench checks](../src/test/release/0.4.0.md)
cover the menu and both forms of travel. The Skyrim checks use the engine's
fast travel call. Manual map input, third-party travel systems and long-term
balance in normal play remain unverified.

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
