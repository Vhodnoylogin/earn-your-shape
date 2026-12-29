# Earn Your Shape 0.3.0 for Skyrim Special Edition

![A covered HIMBO character before training and on day 30](https://github.com/Vhodnoylogin/earn-your-shape/releases/download/v0.3.0/Earn-Your-Shape.png)

**Install [EarnYourShape-0.3.0-SE.zip](https://github.com/Vhodnoylogin/earn-your-shape/releases/download/v0.3.0/EarnYourShape-0.3.0-SE.zip)** in MO2 or Vortex. One FOMOD replaces the two game downloads from 0.2.0. Pick a starting mode, then decide whether to include the SkyUI menu.

- **Muscle only** tracks six muscle groups independently. Activity builds them up and inactivity lets them decline.
- **Muscle and body fat** adds food and energy use. A sustained deficit limits muscle growth and eventually stops it. A surplus softens definition.
- **Muscle and body fat (Survival)** reads the player's hunger from Bethesda's Survival Mode. Enable Survival separately. Nutrition pauses if the provider is off or unavailable.

Back up the save and its matching SKSE co-save, then replace the old mod in full. Keep the SkyUI option if your save already uses the menu. A previous menu choice is saved with the character. Use the default action on **General → Mode** to restore the choice from the installer.

Install SKSE, Address Library, the x64 Visual C++ runtime and RaceMenu with BodyMorph. Build your supported body and outfits with **Build Morphs**. Profiles cover HIMBO, CBBE, 3BA and BHUNP. The game plugin does not require CLAW or Morphbench.

[Installation and settings](https://github.com/Vhodnoylogin/earn-your-shape/blob/main/development/earn-your-shape/src/main/resources/USER.md) · [Руководство на русском](https://github.com/Vhodnoylogin/earn-your-shape/blob/main/development/earn-your-shape/docs/guide.ru.md) · [Verification on SE 1.7.104](https://github.com/Vhodnoylogin/earn-your-shape/blob/main/development/earn-your-shape/src/test/release/0.3.0.md)

## Other downloads

- [Interactive comparisons](https://github.com/Vhodnoylogin/earn-your-shape/releases/download/v0.3.0/EarnYourShape-0.3.0-Gallery.zip) — extract and open `index.html` locally. The screenshots use one HIMBO character, a fixed camera per pair, an accelerated calendar and scripted exercise. The food comparison shows the same trained character before and after a scripted surplus.
- [Morphbench editor](https://github.com/Vhodnoylogin/earn-your-shape/releases/download/v0.3.0/EarnYourShape-MorphBench-0.3.0.zip) — load in [MorphBench 0.11.0](https://github.com/Vhodnoylogin/morphbench/releases/tag/v0.11.0) to preview workouts and tune profiles. The editor reads paired geometry on the same revision where supported, with a fallback for earlier SDK v1 hosts.
- [Source and build inputs](https://github.com/Vhodnoylogin/earn-your-shape/releases/download/v0.3.0/EarnYourShape-0.3.0-source.zip) — includes the mod, editor and reviewed dependencies. Both builds use the same projection from CLAW 0.14.0. See the [build guide](https://github.com/Vhodnoylogin/earn-your-shape/blob/main/development/earn-your-shape/docs/build.md) for required external tools.

## Test scope

The three modes were tested on Windows x64 and Skyrim SE 1.7.104. One automated run crashed during an immediate console transfer from the new-game world to QASmoke, before the movement scenario began. The cause is unresolved. A separate new game passed all 17 startup checks in Realm of Lorkhan without the immediate transfer. Movement and save/load passed on a prepared character. See the [SE test notes](https://github.com/Vhodnoylogin/earn-your-shape/blob/main/development/earn-your-shape/src/test/release/0.3.0.md) for the setup and results. The four editor profiles were checked separately. VR and other game versions remain unverified.
