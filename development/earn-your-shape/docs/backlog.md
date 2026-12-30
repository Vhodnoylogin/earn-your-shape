# Earn Your Shape backlog

## After 0.4.0

See [goals](../../../goals.md) for delivery targets.
The [training request](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182871126)
is being explored through in-world targets and equipment only. No training
power is planned.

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
the other mod. Direct adapters for SunHelm and iNeed
are outside the current plan by owner decision. Keep the existing
Bethesda integration and expose the active source in the status page.

### Already addressed

- [MO2 warning about the optional ESP](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182785851)
  was [fixed in 0.3.1](../src/test/release/0.3.1.md). The header uses Form 44.
- [Survival Mode Improved SKSE](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182798058)
  already works through Bethesda's hunger globals in the
  [0.3.1 test](../src/test/release/0.3.1.md#survival-mode-improved-skse-171)
  and [0.4.0 final SE package test with SMI 1.7.1](../src/test/release/0.4.0.md#skyrim-se-17104).
- Internal testing exposed a missed first NPC meal after a mode change.
  The fix is included in the 0.4.0 branch. See the [test history](../src/test/release/0.4.0.md).
