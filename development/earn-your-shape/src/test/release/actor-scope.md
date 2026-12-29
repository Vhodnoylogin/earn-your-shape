# Actor scope development checks

2026-12-28, Windows x64, source CommonLibSSE, SkyUI SDK 835428728e23.
The offline build compiled the DLL, the optional regular ESP, both authored
PEX files and the private LPReleaseRead observer. All 19 native tests passed.
The selection test checked 102 assertions, including all nine mode/scope
combinations and independent resets. The inspector accepted 21 synthetic
co-saves and rejected 26 malformed ones. The Python suite passed 305 tests
with 43 skipped cases requiring optional inputs. MO2 API Bridge enumerated
all 32 subsets of the two installer groups and accepted exactly six plans.

The [managed scenario](actor_scope.py) is prepared but has no game
result. Autotest SE 0.5.1 collects SKSE and game loader logs from outside
the workspace. Its collection settings do not redirect those writes.
The compiled scripts, scenario assertions and older nutrition-only game
checks do not verify the new GFx row, restoration or NPC visuals in Skyrim.
