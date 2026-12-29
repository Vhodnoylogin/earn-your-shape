# Actor scope development checks

2026-12-28, Windows x64, source CommonLibSSE, SkyUI SDK 835428728e23.
The offline build compiled the DLL, the optional regular ESP, both authored
PEX files and the private LPReleaseRead observer. All 19 native tests passed.
The selection test checked 102 assertions, including all nine mode/scope
combinations and independent resets. The inspector accepted 21 synthetic
co-saves and rejected 26 malformed ones. The Python suite passed 305 tests
with 43 skipped cases requiring optional inputs. MO2 API Bridge enumerated
all 32 subsets of the two installer groups and accepted exactly six plans.

## 0.3.0 after removal of the runtime list, 2026-12-29

The local candidate replaces only `SKSE/Plugins/LivingPhysique.dll` in the
installer below. The new DLL SHA-256 is
`063076d6b4813d942168e1e750a6e24c7a4beebabb876080eb0126d190746086`.
The [offline entry point test](../python/check_skse_entrypoints.py) reads
the exported SKSE data, checks discovery with synthetic hosts and checks
rejection of invalid arguments and the editor. It does not start the game.

Two queue-managed SE 1.7.104 runs used SKSE 2.3.1, Address Library, SkyUI,
RaceMenu NG and the installed HIMBO NeverNude setup. Each pinned 22 VFS
files. Both restored the profile, kept original saves unchanged and closed
the launch notice without restoration errors.

| Managed run | Steps | Observation |
| --- | ---: | --- |
| 20261229-144755-3862ec | 199 | GFx values and native reads passed, but opening the inner panel directly left the journal on top. All images were rejected. |
| 20261229-145433-f9bb5c | 201 | The journal's `ConfigPanelOpen` displayed General and both selectors. Ten original 3360 × 1890 frames were inspected against the capture markers, including the six highlighted choices. |

The second run confirmed that **Muscle and body fat** and **Player and
followers** persisted after reloading. The follower morph reached 0.035469,
cleared on dismissal and returned at the same value in all-NPC mode. Back
in player-only mode the contribution was zero with arm progress 0.113080
preserved. The Survival menu choice was applied. The separate food and
official hunger scenarios below used the preceding DLL. No game run here
qualifies another runtime or store.

### 0.3.0 build comparison

With MSVC 19.51.36256.0 a source-kit rebuild reproduced the tested DLL
and, with the original verified PEX and ESP inputs, the entire FOMOD ZIP
(`45580cd4ccef6733045e74836491c44e6d8c4291c2a22a3a81514f29c680b893`).
Both the matching and differing builds passed the 20 CTest checks.
Byte identity varied between compilations of the unchanged entry point,
including a clean single-job build. In the first differing DLL the machine
code difference was in the MSVC standard library's `_Integer_to_chars`
specialization. Use actual hashes to identify a game-tested build.

## 0.3.0 Nexus candidate, 2026-12-29

Skyrim SE 1.7.104, SKSE64 2.3.1, Address Library, SkyUI, RaceMenu NG,
HIMBO with its RaceMenu plugin, XPMSSE skeleton and the installed NeverNude
BodySlide output. Autotest SE 0.5.1 used the shared launch queue and a
disposable profile. Each run checked 24 VFS files, including the mod, the
two menu files, the RaceMenu provider, the HIMBO meshes and their TRI.
All three started from the same muscle-only installation with SkyUI.
The readback script and time controls were test inputs outside the installer.

| Managed SE run | Steps | Observations |
| --- | ---: | --- |
| 20261229-134456-f494fe | 171 | [Both selectors](actor_scope.py) displayed and accepted all three choices. GFx text and native reads matched. Muscle and body fat plus Player and followers survived save and reload. Resetting either field left the other intact. |
| 20261229-135005-3a4c77 | 82 | [Standalone via SkyUI](modes.py) credited six actual apples. Reserve reached 0.14278 and the Chubby morph 0.005534. After loading, reserve was 0.14258. With exercise and 16 accelerated in-game days without food it reached −1. Arm condition fell below zero and further exercise could not restore it. |
| 20261229-135541-da798f | 89 | SkyUI selected Survival. With official Survival off, reserve stayed at zero after food and training. After the exact localized prompt, the official enabled flag read 1. Hunger changed 145 → 127 → 109 → 91 → 73 → 55 over five apples. Training spent reserve and left official hunger at 127. Reserve turned positive only once fed. |

The NPC test moved Faendal into QASmoke. In player-only mode, NPC training
was rejected. As a teammate he received a scripted 600-second swimming load.
His arm condition reached 0.113080 and his ArmsFore contribution was 0.035469.
Player arm condition stayed at zero. Dismissal cleared Faendal's contribution,
all-NPC mode restored it, and player-only mode cleared it without losing his
progress. This checks a RaceMenu value. Visual fidelity and other NPC types remain outside
this test.

All runs exited normally, restored the setup with no errors, retained the
original saves unchanged and closed their queue entries. The first two
configuration checks ran no game. Subject reads must be registered, and only
the disposable attempt may save and reload. The two tested files for MCM are
the ESP and its compiled script. These checks do not cover VR, other game
versions, or a migration from an older save.

### Tested runtime file hashes (SHA-256)

- `SKSE/Plugins/LivingPhysique.dll` `add6f03477afb335993afea908e1dcfd2a15961452a6e567fa7010608a526219`
- `Scripts/LivingPhysique.pex` `04fbd965d7982679a1c1128f3db06851634974ec098438c1d3abf67c46e82b17`
- `LivingPhysiqueMCM.esp` `acaa379a77a02688635d1ace191c86f2fa4fc06662d43ba45e670455ecf8886c`
- `Scripts/LivingPhysiqueMCM.pex` `3a6b19a3b47114b18bf6aad3399daf0d3b9f0fdec25e183fbcd2495f448e06b2`
