# Earn Your Shape — product concepts

A character's appearance should tell the story of how they live. Two characters
starting from the same preset should gradually look different if one travels
and fights while the other stays idle. Changing their habits should change
that trajectory. Players should be able to explain the difference.

These are enduring design goals and review questions. A release can meet them
to varying degrees. Keep dates, milestones and completion in `goals.md`, and
record measured results in the [release checks](development/earn-your-shape/src/test/release/).
The [architecture map](development/earn-your-shape/docs/architecture.md)
locates the implementation.

## 1. Earn muscle through play

**Skyrim adapter** translates gameplay into evidence of effort. **Fitness**
assigns load to arms, shoulders, chest, core, back and legs. Each region has
its own training history, daily limit and grace period before decline.

**Check:** Compare walking and riding the same fast-travel route. Only the
walker earns walking exercise. Compare training with prolonged inactivity.
Untrained regions should lose condition independently. In VR, verify actual
movement, hits, swimming and teleportation separately. A change of coordinates
alone cannot establish physical effort.

## 2. Let nutrition change the outcome

**Hunger** models energy, reserves and the effect of a sustained deficit on
muscle. **Survival Mode adapter** reads Bethesda's hunger for the player
when available. **Simulation** coordinates nutrition and training on one
timeline, advancing elapsed time once before applying an event.

**Check:** Replay the same training with different diets. In muscle-only mode
the diets should make no difference. With internal nutrition, sustained
surplus and deficit should diverge. Food from other mods should work without
a hand-maintained item list. With Survival Mode active, one meal must not
relieve the same hunger twice. These are game units, not real calories.

## 3. Give each character their own history

**Actors** determines who participates and keeps histories separate.
**Scheduling** orders observations and prevents outdated calculations from
replacing newer ones. **Serialization** preserves progress across saves.
**Common** supplies shared rules for valid values, identifiers and time.

**Check:** Train one follower and leave another idle. Save, reload and
compare both histories. Switching between player, followers and wider NPC
coverage must not transfer progress or replay old actions. Returning to an
earlier save must not import later gains.

## 4. Show progress on the player's chosen body

**Morphs** maps condition and reserves to existing body sliders through a
body profile and CLAW Projection. **RaceMenu adapter** applies and removes
only EYS's contribution. Creating new BodySlide shapes belongs to the
separate Shape Your Body project.

**Check:** Start with two different presets. Neutral condition should preserve
each baseline. Training should visibly affect the intended regions on a
compatible body. Clearing EYS must preserve other mods' contributions.
Check the visible result as well as the numbers. Clothes need corresponding
morph data to follow the body.

## 5. Make the result understandable and controllable

**MCM** gives players access to modes, scope, condition and balance.
**Configuration** defines the rules, activity matrix and body profiles.
**Papyrus** exposes supported operations to scripts.

**Check:** Change a setting through SkyUI, reopen the page and observe its
effect during play. A balance change should affect future progress without
silently erasing earned condition. A player should be able to tell which
regions are improving and why.

## 6. Make experiments repeatable outside Skyrim

**Workbench** exposes the same simulation to native tools and WebAssembly.
The **MorphBench plugin** lets authors edit and export the matrix and replay
actions and pauses against an unchanged starting model.

**Check:** With identical starting state, rules, elapsed time and events,
compare the final condition and morph values in the editor and game model.
Changing playback speed must not change the outcome. Separately verify that
Skyrim actually delivers those events and renders the result.
