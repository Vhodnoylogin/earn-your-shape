# Earn Your Shape backlog

## 0.4.0 · Fast travel and muscle loss

**Planned.** [Krou705’s question on Nexus](https://www.nexusmods.com/skyrimspecialedition/mods/198750?tab=posts&comment_id=182826138)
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

**Balance to verify.** Compare the same trip with and without walking credit.
With the default setting, 48 game hours contribute 12 hours towards inactivity
before applying the grace period. Check that walking reduces loss in the
affected regions without granting an entire day's workout on a short trip.
Waiting, sleeping and scripted teleports must not earn walking credit.
