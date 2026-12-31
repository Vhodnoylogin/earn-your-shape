# Earn Your Shape goals

Dates use local calendar days (YYYY-MM-DD). An empty completedAt means open.
targetVersion is the planned EYS milestone. targetGameVersions describes
coverage, not a runtime allowlist. For design and study goals the milestone
is for a decision, not delivery of a feature. Close each goal with evidence.
See [design notes](development/earn-your-shape/docs/gameplay-plans.md)
and [community requests](development/earn-your-shape/docs/backlog.md).

```json
[
  {
    "id": "EYS-DP",
    "title": "Prepare Earn Your Shape for Nexus Donation Points opt-in",
    "kind": "verification",
    "createdAt": "2026-12-31",
    "targetVersion": "0.5.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "2026-12-31",
    "acceptance": "Audit both Nexus downloads against release hashes. Record the commercial licence or explicit DP permission for each bundled component, including linked code and JS/WASM. Separate external requirements. Resolve unclear rights by permission, replacement or removal. Verify notices, credits, AI disclosures and a clear link to matching corresponding source on GitHub. Check Mod Rewards eligibility and enable only on explicit owner instruction.",
    "evidence": "https://www.nexusmods.com/skyrimspecialedition/mods/198750 confirmed participation after owner-authorized opt-in. Added direct GitHub v0.4.0 source kit link and clarified AI use. Recheck changed files and update source link for 0.5.0.",
    "runtime": "0.4.0 NOTICES: MIT for EYS, CLAW Projection, JSON, fmt, spdlog, DirectXMath and DirectXTK. BSD terms for OpenVR and rapidcsv. CommonLibSSE-NG GPLv3 with upstream exceptions and legacy MIT notice. Corresponding source includes CommonLibSSE-NG and linked inputs. RaceMenu, SkyUI, SKSE and bodies are external.",
    "editor": "0.4.0 notices.json: EYS, CLAW Projection and JSON MIT, Emscripten MIT option, musl MIT with component notices, LLVM libc++, libc++abi, libunwind and compiler-rt Apache 2.0 with LLVM exceptions. No models included.",
    "baseline": "Nexus 198750 files 871704 and 871705 match GitHub v0.4.0. NOTICES and notices.json present. Source kit includes CommonLibSSE-NG 0c95630. Nexus links to the repository root. Not opted in.",
    "rules": "https://help.nexusmods.com/article/68-donation-points-system-terms-of-service"
  },
  {
    "id": "EYS-SMI",
    "title": "Confirm the existing SMI 1.7.1 result for the published build",
    "kind": "verification",
    "createdAt": "2026-12-31",
    "targetVersion": "0.4.0",
    "targetGameVersions": [
      "SE 1.7.104"
    ],
    "completedAt": "2026-12-31",
    "acceptance": "Check feeding, reload and disabling Survival against the final SE package report. No new hunger adapter.",
    "evidence": "development/earn-your-shape/src/test/release/0.4.0.md#skyrim-se-17104",
    "run": "20261230-162938-6bb403"
  },
  {
    "id": "EYS-STATUS",
    "title": "Show physical condition in SkyUI",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.5.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "2026-12-31",
    "evidence": "development/earn-your-shape/src/test/release/0.5.0.md#history-and-action-audit",
    "acceptance": "Show six signed conditions, daily loads, last training, grace remaining, 24-hour changes, reserve, active source and limits on growth. Distinguish unavailable history from zero.",
    "workBranch": "dev/condition-menu",
    "checkpoint": "72c5e43"
  },
  {
    "id": "EYS-BALANCE",
    "title": "Expose balance controls in SkyUI",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.5.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "2026-12-31",
    "evidence": "development/earn-your-shape/src/test/release/0.5.0.md#skyui-slider-inputs-2026-12-31",
    "acceptance": "Slow, Balanced, Fast and Custom. Adjust gain, loss, grace, daily cap, fat gain and loss, energy use, nutrition influence and player/NPC multipliers. Preserve custom ratios and verify save, reload and reset.",
    "workBranch": "dev/condition-menu",
    "checkpoint": "14418c0"
  },
  {
    "id": "EYS-VR",
    "title": "Audit how VR actions reach EYS",
    "kind": "study",
    "createdAt": "2026-12-31",
    "targetVersion": "0.5.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "2026-12-31",
    "evidence": "development/earn-your-shape/src/test/release/0.5.0.md#action-signals",
    "acceptance": "Compare real action signals and negative controls for SE and VR. Record physical, virtual and API-only coverage separately. Identify losses and duplicates before adding detectors.",
    "workBranch": "dev/condition-menu",
    "checkpoint": "72c5e43"
  },
  {
    "id": "EYS-DUMMIES",
    "title": "Design in-world training using practice targets and strength equipment",
    "kind": "design",
    "createdAt": "2026-12-31",
    "targetVersion": "0.5.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "2026-12-31",
    "acceptance": "Specify existing targets, optional new stations, interaction, interruption and duplicate prevention for SE and VR. Design only. No training power.",
    "evidence": "development/earn-your-shape/docs/gameplay-plans.md#practice-targets-and-strength-stations-design-only"
  },
  {
    "id": "EYS-TRAINING-STATIONS",
    "title": "Implement practice targets and optional strength stations from EYS-DUMMIES",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.7.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Verify one award per confirmed target hit or completed repetition. Reject misses, interruptions and duplicate credit. Check controller interaction in VR without forcing the camera."
  },
  {
    "id": "EYS-WORK",
    "title": "Recognize physical work",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.6.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Count completed wood chopping, mining, smithing and sharpening cycles once. Reject purchases, transfers, cancelled use and duplicate API credit."
  },
  {
    "id": "EYS-COMBAT",
    "title": "Differentiate combat effort",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.6.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Separate unarmed hits, shield bashes and one-handed and two-handed weapons without stacking extra credit on existing melee. Verify both hands and VR contacts."
  },
  {
    "id": "EYS-TRAVEL",
    "title": "Account for movement and load",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.6.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Evaluate jumps, carried load, armour and saddle balance. No walking credit while mounted, no jumps on falls, no double counting fast travel."
  },
  {
    "id": "EYS-FOOD",
    "title": "Calculate portions without food lists",
    "kind": "feature",
    "createdAt": "2026-12-31",
    "targetVersion": "0.5.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Use record data for standalone meals. Cover modded foods, missing or unknown keywords, extreme weights, drinks, potions and poisons. Verify player, NPC and MorphBench parity. Preserve existing Survival delegation."
  },
  {
    "id": "EYS-RECOVERY",
    "title": "Model sleep and training recovery",
    "kind": "design",
    "createdAt": "2026-12-31",
    "targetVersion": "0.7.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Design optional pending training, sleep versus waiting, insufficient nutrition, elapsed time and save/load. No gameplay change until reviewed."
  },
  {
    "id": "EYS-DIGESTION",
    "title": "Model gradual digestion",
    "kind": "design",
    "createdAt": "2026-12-31",
    "targetVersion": "0.7.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Describe delayed reserve changes, multiple meals, long time jumps and integration with existing hunger sources. Design only."
  },
  {
    "id": "EYS-NPC",
    "title": "Explore individual NPC lifestyles",
    "kind": "design",
    "createdAt": "2026-12-31",
    "targetVersion": "0.7.0",
    "targetGameVersions": [
      "SE/AE",
      "VR"
    ],
    "completedAt": "",
    "acceptance": "Compare observed routines, conservative maintenance and optional profession hints. Bound background costs and exclude double credit. Design only."
  }
]
```
