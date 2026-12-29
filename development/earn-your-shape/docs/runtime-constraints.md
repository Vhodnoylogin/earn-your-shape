# Runtime boundaries

SKSE discovers the plugin through its Address Library declaration or the
legacy query export. Both use the same plugin identity. CommonLib selects
the game layout at runtime. Earn Your Shape does not keep a list of game
versions or pair them with specific SKSE builds. The Creation Kit is excluded.
Loading still requires the task, serialization, Papyrus and messaging interfaces.
Install SKSE, Address Library and RaceMenu for the actual game version.
The offline [DLL check](../src/test/python/check_skse_entrypoints.py) exercises
discovery only. See the [in-game checks](../src/test/release/0.3.0.md)
for the versions and configurations actually tested.

Keep calculations and validation independent of Skyrim. Mutable simulation and
runtime state have explicit owners. All engine and RaceMenu access runs on the
game task thread. Write contributions under `LivingPhysique.Morphs`. Remove
the former `LivingPhysique.esp` contribution when rebuilding or clearing an actor.
Preserve other mods' keys and ActorBase weight.

Generated build/package files
stay in target or an external build path. Do not install, edit MO2, launch Skyrim,
or change RaceMenu as part of ordinary build/test commands. The
[SE release checks](../src/test/README.md) use a separate test profile and
Skyrim Autotest with the shared launch queue. The Skyrim adapter captures scalar observations
and applies ready morphs. The scheduler owns independent per-actor states and the
pure numerical worker. Separate player/companion/all-NPC switches preserve the
player-only default. See development/earn-your-shape/docs/deferred-runtime.md for actual boundaries,
bounded admission, time, pause and persistence semantics. Chronological
age remains outside the product. Optional nutrition has its own reserve,
disabled by default. A sustained deficit affects muscle maintenance through
the same simulation in the DLL and WASM workbench. Read-only
Survival Mode integration must preserve availability and never modify its globals.

