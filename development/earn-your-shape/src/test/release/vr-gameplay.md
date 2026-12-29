# Skyrim VR 1.4.15 • 0.3.0 verification

On 2026-12-29 the Windows x64 build with DLL SHA-256
`46ab9b5e9a9db495002282f42dd427f0e11cc9c38785c85c19284838ecee44d4`
passed the [gameplay and menu scenarios](vr_gameplay.py) in Skyrim VR. The
shared Launch Queue and Skyrim Autotest 0.5.1 ran each in a fresh temporary
profile. All three returned exit code 0 with normal close, unchanged original
saves, successful restoration, no restoration errors and a closed ticket.

| Run | Steps | Observations |
| --- | ---: | --- |
| 20261229-160218-0c427a | 54 | NEW reached RealmLorkhan. The player was tracked before any save. Swimming, eating, a save and reload, and Ysolda's independent training passed. |
| 20261229-160718-ef1f43 | 89 | After loading an owned save, SkyUI VR displayed General. Both selectors applied and reported each of their three values. |
| 20261229-161031-986a8c | 86 | The same SkyUI VR checks passed directly after NEW, without saving or loading. |

## What was measured

The player started with neutral arms. A 600-second swimming load submitted
through the mod API gave 0.113080 for arms and legs and 0.035469 for the
player's `ArmsFore` value under `LivingPhysique.Morphs`. The standalone
nutrition choice was followed by three actual in-game apples. Inventory
went from three to zero and reserve reached 0.071394. An owned ESS and SKSE
co-save were written, the mode was switched off, and loading restored
standalone nutrition, reserve 0.071242, arm condition and the keyed morph.
The game process stayed the same and Autotest observed a new world generation.

Player-only selection rejected training for Ysolda. Including all NPCs
accepted the same load. Her CBBE `MuscleArms` value went from zero to
0.035469. Returning to player only cleared her contribution and kept her
arm condition at 0.113080. Player progress was unchanged. The menu runs
checked the displayed strings and the native mode and scope after each
selection. Choosing Survival in VR verifies the setting only. The Bethesda
hunger provider was tested separately on SE.

## Repeating the check

The test used SKSEVR 2.0.12, VR Address Library, SkyUI VR 1.2.2, Skyrim VR
Tools, VRIK, XPMSSE, Realm of Lorkhan, the installed CBBE body with matching
TRI, RaceMenu data and scripts and RaceMenu VR 0.5. The VFS check excluded
`skee64.dll` and selected `skeevr.dll`. RaceMenu BodyMorph connected. The
installed female TRI contained `MuscleArms`. Choose the muscle-only start
with MCM, player only, and set `femaleProfile` to `cbbe` for this body.
The test used the private [observer](../papyrus/LPReleaseRead.psc),
DevBench 1.43.0, virtual HMD and controllers, owned save mapping and
`main-menu-v1` shutdown. Only the test environment suppressed VRIK's
first-run prompt. The menu scenario expects Earn Your Shape at the first
registered entry and checks its name before selecting it.

Generate JSON with `python -B vr_gameplay.py <new-file>`. Add
`--menu new` or `--menu reload` for the two menu variants. Configuration,
VFS pins, the local save directory and a virtual driver belong to the test
environment. Run config-check for each scenario and use a separate managed
launch through the shared queue. No private settings, logs or saves ship.

These checks used actual game code with virtual devices. They did not
measure headset rendering, physical motion, garment fit or a male HIMBO
mesh in VR. RaceMenu readback alone does not prove vertex movement.

## What the earlier runs found

- `20261229-155006-c4e6b0` reached the world and connected to RaceMenu but
  never tracked the player. There was no new-game notification. The VR-only
  startup path now requires a menu-to-loading transition and two matching
  gameplay observations outside the playroom. Load, revert and native
  session events cancel this path.
- `20261229-155322-fc1f5e` stopped on VRIK's welcome prompt on reload. No
  unknown dialog was accepted. Later tests staged a private `vrik.ini`
  with `firstTimeRunning = 0`.
- `20261229-155622-b7dc41` needed an initial reload to start the previous
  DLL. Its three apples gave only 0.047201. Changing mode had invalidated
  the player's event identity until the next observation. The game task
  now checks the player again immediately under the new settings.
- `20261229-160505-fe5ba8` saw the registered mod but an empty list of
  pages 0.75 seconds after selection. Both successful menu scenarios allowed
  at least 1.6 seconds for each transition. This is a test timing setting.
