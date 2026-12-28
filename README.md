# Earn Your Shape

![Earn Your Shape cover illustration. The same adventurer is slim on the left and muscular on the right.](development/living-physique/src/main/resources/publication/nexus/draft/Earn-Your-Shape-Split.png)

Your character builds muscle through movement and combat. Rest long enough
and the gains fade. With nutrition enabled, meals and activity also change
body fat.

The cover is an illustration. See the [in-game comparison](development/living-physique/src/main/resources/publication/nexus/draft/Earn-Your-Shape.png)
from [Living Physique 0.3.0](https://github.com/Vhodnoylogin/living-physique/releases/tag/v0.3.0).
The new name appears in the installer, SkyUI and MorphBench. Install one
version at a time. The DLL, scripts, optional ESP, configuration directory,
save records and RaceMenu key retain their existing identities.

Earn Your Shape is free of charge and open source. The original code and
documentation are available under the [MIT License](LICENSE). Third-party
components retain their own licenses.

## Skyrim Special Edition

Running trains your legs, melee works your upper body and swimming uses all
six regions. Each region develops separately. Long breaks cost muscle.
Your skills, stats and base weight stay the same.

Open the game installer in MO2 or Vortex and choose one starting mode.

| Mode | What changes |
| --- | --- |
| Muscle only | Training builds muscle. Inactivity reduces it. |
| Muscle and body fat | Exercise and time spend reserves. Eating replenishes them. A sustained deficit costs muscle. A surplus adds body fat. |
| Muscle and body fat (Survival) | Bethesda's Survival Mode supplies hunger. With Survival disabled, nutrition pauses. |

The optional [SkyUI menu](development/living-physique/docs/mcm.md) lets you
change the mode and choose who trains independently. **Applies to** offers
the player alone, the player and current followers, or the player and all
eligible NPCs. Both choices are saved with the character.
It lets you switch modes for a save. Without the menu, no ESP is required.
If updating a save that already uses the menu, keep it installed.

Use SKSE, Address Library, RaceMenu with BodyMorph and a matching BodySlide
body and outfits built with **Build Morphs**. Install each dependency for
your game version. The supported profiles are HIMBO, CBBE, CBBE 3BA and
BHUNP. Only the player is tracked by default.

[Player guide](development/living-physique/src/main/resources/USER.md) ·
[Руководство на русском языке](development/living-physique/docs/guide.ru.md) ·
[SE 1.7.104 verification](development/living-physique/src/test/release/0.3.0.md) ·
[Previous releases](https://github.com/Vhodnoylogin/living-physique/releases)

## Runtime and development

One below-normal-priority numerical worker folds timestamped actions and projects
morphs outside the game thread. A separate bounded queue applies ready results
through SKEE on the game thread. Companions and other NPCs can be enabled
independently. Unloaded actors keep their state and catch up lazily, with
no invented offscreen exercise or meals. See
[deferred-runtime.md](development/living-physique/docs/deferred-runtime.md) for switches, limits,
save semantics and reproducible offline load tests.

The release photographs show a single covered HIMBO setup in Skyrim SE.
Download the [interactive comparisons from 0.3.0](https://github.com/Vhodnoylogin/living-physique/releases/download/v0.3.0/LivingPhysique-0.3.0-Gallery.zip),
extract them and open `index.html` locally. Drag the divider to compare
training, rest and surplus food. The [test notes](development/living-physique/src/test/release/0.3.0.md)
explain the accelerated calendar and scripted activity.
The [Morphbench editor](development/morphbench-plugin/README.md) exercises
the same C++ model on all four profiles. Clothing, custom presets,
animation and physics can change the in-game result.

**Reproducing the screenshots.** The [tested setup](development/living-physique/src/test/release/0.3.0.md#test-setup)
uses the HIMBO Vanilla High Poly Nevernude build with morphs and matching BnP
Male Skin 2.1 head, body and hand textures. You can choose any supported body.
If the neck tone changes abruptly, inspect the winning texture files in your
mod manager. During testing, a direct jump from the main menu
to a cell also skipped the player's skin tint. The photographed character
went through character creation and retained the tint after a reload.

Production code and resources live in `development/living-physique/src/main/`.
Offline tests and inspection scenarios live in `development/living-physique/src/test/`. Generated files are
kept in ignored `target/` or an explicit external build directory. The development checkout excludes game assets and external SDKs.
The separate source companion contains matching redistributable build inputs.

See the [architecture](development/living-physique/docs/architecture.md), [build guide](development/living-physique/docs/build.md)
and [test instructions](development/living-physique/src/test/README.md). The initial configuration is editable JSON.

The editor compiles this repository’s portable C++ into WebAssembly. Its dependency lock pins the actual
simulation, parser, activity classifiers, codec and body profiles. The JSONL
comparison executable and protocol are documented in `development/living-physique/docs/workbench.md`.
The workbench edits both matrices and regional growth/decline rates, replays a
sequence of activity, combat and meals, and exports native settings and profiles.
Build it from this checkout with [the editor instructions](development/morphbench-plugin/src/main/docs/build.md).
Install the editor ZIP into Morphbench. The game archive stays independent.

The source-grounded [matrix and actor-scheduling design](development/living-physique/docs/matrix-runtime-design.md)
compares CLAW and Earn Your Shape and specifies numeric result storage. The
background actor runtime binds its named state and morph outputs to the same
pinned numerical matrix evaluator used by CLAW. Activity, nutrition and engine
interpretation remain outside that evaluator. Native and Morphbench builds
compile CLAW's projection v1 header and template implementation separately.
The [input manifest](development/living-physique/src/main/dependencies/projection-source.json)
pins the reviewed files at [CLAW 0.14.0](https://github.com/Vhodnoylogin/claw/tree/c05ab71a8012faaf35764f5480bcaa89d22a4848/development/common%20part).
Both development builds read them directly from the neighboring checkout
or `CLAW_COMMON`. No CLAW installation is needed to play. See the
[build instructions](development/living-physique/docs/build.md).

The [two-layer profile format](development/living-physique/docs/matrix-layers.md) authors athletic
and nutrition coefficients separately over one shared output list. Current
defaults use signed endpoint S responses with provisional endpoint coefficients.
Native and WebAssembly results matched exactly in the release scenarios.
Default pacing remains a balance choice.

[Papyrus integrations](development/living-physique/docs/integration-api.md) can report actual actions
for the player or a selected NPC and read cached condition/nutrition snapshots.
Bounded numerical backpressure retains event receipts; a blocked hit's two actor
commands are admitted atomically before its receipt is acknowledged. The
[observed-form event fence](development/living-physique/docs/event-form-boundary.md) rejects stale or
unknown participant origins. LPIN schema 4 preserves sampled food rules across
save/load, with readers for schemas 1–3. Newly seen actors can lose an action
before their first safe sample.

## Architecture and source layout

The repository’s `architecture/graph/graph-snapshot.json` retains historical paths from 9df8c13f4820943379b9c68558a67d14aa39cd22. Resolve old src/ under development/living-physique/, main and test docs under development/living-physique/docs/ and development/living-physique/docs/testing/, and native build and package scripts under development/living-physique/tools/. The editor lock uses paths relative to development/living-physique/.

See [runtime boundaries](development/living-physique/docs/runtime-constraints.md) and [editor constraints](development/living-physique/docs/editor-constraints.md).

## Inspiration

[Krou705’s question on the CLAW discussion page](https://www.nexusmods.com/skyrimspecialedition/mods/194798?tab=posts&comment_id=178770588#comment-178770588)
about [Pumping Iron](https://www.nexusmods.com/skyrimspecialedition/mods/13434)
and [Stay In Shape](https://www.nexusmods.com/skyrimspecialedition/mods/50371)
inspired this project. Earn Your Shape works independently of all three.
