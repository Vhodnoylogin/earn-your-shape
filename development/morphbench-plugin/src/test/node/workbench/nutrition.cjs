"use strict";
const { test, check, equal, copy, numericCompare, tolerance } = require("../support/checks.cjs");

module.exports = async function nutrition({ config, base, both, invalid }) {
  await test("optional nutrition shares native/WASM food balance and leaves fitness independent", async () => {
    const cfg = copy(config);
    cfg.settings.nutrition = {
      mode: "standalone",
      basalPerDay: 3,
      reserveDays: 14,
      foodPortion: 1,
      maxMeal: 8,
    };
    const req = (op, extra = {}) => base("himbo", op, { config: cfg, ...extra });
    const description = (await both(req("describe"))).w;
    equal(description.stateCodec.bytes, 192, "Current state includes bounded nutrition state");
    equal(description.nutrition.mode, "standalone", "Native description returns editable nutrition rules");
    let state = (await both(req("initial", { day: 0 }))).w;
    const fed = (await both(req("feed", { state: state.state, day: 0, portions: 6 }))).w;
    check(fed.nutrition.reserve > 0, "Food adds reserve at the current day");
    equal(fed.regions, state.regions, "A meal itself does not train or age muscles");
    equal(fed.day, 0, "Food does not invent elapsed time");
    const hungry = (await both(req("advance", { state: state.state, day: 7 }))).w;
    check(hungry.nutrition.reserve < 0, "No food over elapsed days causes visual depletion");
    const half = (await both(req("advance", { state: state.state, day: 3.5 }))).w;
    const split = (await both(req("advance", { state: half.state, day: 7 }))).w;
    numericCompare(hungry.nutrition, split.nutrition, "Partition-invariant nutrition depletion");
    let balanced = state,
      excess = state;
    for (let day = 1; day <= 14; day++) {
      balanced = (await both(req("feed", { state: balanced.state, day, portions: 3 }))).w;
      excess = (await both(req("feed", { state: excess.state, day, portions: 6 }))).w;
    }
    check(
      Math.abs(balanced.nutrition.reserve) < tolerance,
      "Default daily requirement balances food at the tested cadence"
    );
    check(excess.nutrition.reserve > 0.99, "Repeated surplus reaches the bounded fat endpoint");
    equal(excess.regions, balanced.regions, "Surplus nutrition does not change the six muscle states");
    const off = copy(cfg);
    off.settings.nutrition.mode = "off";
    const disabled = (await both(base("himbo", "advance", { config: off, state: excess.state, day: 40 }))).w;
    equal(
      disabled.nutrition.reserve,
      excess.nutrition.reserve,
      "Disabled nutrition preserves reserve without consuming elapsed demand"
    );
    equal(disabled.nutrition.source, "off", "Disabled source is explicit");
    const noFat = (await both(base("himbo", "evaluate", { config: off, state: excess.state }))).w;
    check(
      Object.keys(excess.morphs).some(name => excess.morphs[name] !== noFat.morphs[name]),
      "Authored nutrition targets affect actual projection when enabled"
    );
    for (const portions of [-1, 0, 8.01]) await invalid(req("feed", { state: state.state, day: 0, portions }));
  });
  await test("activity expends body reserve after the regional muscle quota is exhausted", async () => {
    const cfg = copy(config);
    cfg.settings.nutrition = {
      mode: "standalone",
      basalPerDay: 3,
      reserveDays: 14,
      foodPortion: 1,
      maxMeal: 8,
    };
    cfg.settings.activities.run.energyPerUnit = 0.001;
    const req = (op, extra = {}) => base("himbo", op, { config: cfg, ...extra });
    const description = (await both(req("describe"))).w;
    equal(
      description.activityMatrix.rows.find(row => row.activity === "run").energyPerUnit,
      0.001,
      "Editable per-activity energy comes from C++ description"
    );
    let state = (await both(req("initial", { day: 0 }))).w;
    for (let meal = 0; meal < 5; meal++)
      state = (await both(req("feed", { state: state.state, day: 0, portions: 8 }))).w;
    const first = (await both(req("activity", { state: state.state, day: 0, activity: "run", units: 10000 })))
      .w;
    const second = (await both(req("activity", { state: first.state, day: 0, activity: "run", units: 10000 })))
      .w;
    check(first.nutrition.reserve < state.nutrition.reserve, "Exercise reduces positive fat reserve");
    check(
      second.nutrition.reserve < first.nutrition.reserve,
      "Further exercise still burns energy at a muscle-growth cap"
    );
    equal(second.regions.legs.condition, first.regions.legs.condition, "Same-day muscle gain remains capped");
    equal(
      second.effects.regions.legs.acceptedLoad,
      0,
      "Energy burn does not invent additional accepted muscle load"
    );
    equal(second.day, 0, "Exercise quantities do not secretly advance time");
    const off = copy(cfg);
    off.settings.nutrition.mode = "off";
    const disabled = (
      await both(
        base("himbo", "activity", { config: off, state: state.state, day: 0, activity: "run", units: 10000 })
      )
    ).w;
    equal(
      disabled.nutrition.reserve,
      state.nutrition.reserve,
      "Disabled nutrition ignores the activity energy column"
    );
    const free = copy(cfg);
    free.settings.activities.run.energyPerUnit = 0;
    const noCost = (
      await both(
        base("himbo", "activity", { config: free, state: state.state, day: 0, activity: "run", units: 10000 })
      )
    ).w;
    equal(
      noCost.nutrition.reserve,
      state.nutrition.reserve,
      "An explicit zero-cost activity does not burn reserve"
    );
  });
  await test("Survival samples select availability without duplicating standalone hunger", async () => {
    const cfg = copy(config);
    cfg.settings.nutrition = { mode: "survival", basalPerDay: 3, reserveDays: 14, foodPortion: 1, maxMeal: 8 };
    const req = (op, extra = {}) => base("cbbe", op, { config: cfg, ...extra });
    const start = (await both(req("initial", { day: 0 }))).w;
    equal(start.nutrition.source, "unavailable", "Missing explicit Survival is not silently standalone");
    const missing = (await both(req("advance", { state: start.state, day: 14 }))).w;
    equal(missing.nutrition.reserve, 0, "Missing Survival never fabricates starvation");
    const wellFed = { available: true, enabled: true, hunger: 0, wellFedThreshold: 0.08 };
    const stable = (await both(req("advance", { state: start.state, day: 14, survival: wellFed }))).w;
    equal(stable.nutrition.reserve, 0, "Well-fed Survival replaces standalone basal demand");
    const starving = { ...wellFed, hunger: 1 };
    const depleted = (await both(req("advance", { state: start.state, day: 14, survival: starving }))).w;
    equal(depleted.nutrition.reserve, -1, "Maximum sampled Survival hunger drains the bounded reserve");
    const relief = (
      await both(req("feed", { state: depleted.state, day: 14, portions: 6, survival: starving }))
    ).w;
    equal(
      relief.nutrition.reserve,
      depleted.nutrition.reserve,
      "A hungry meal leaves ordinary hunger relief to Survival"
    );
    const surplus = (await both(req("feed", { state: start.state, day: 0, portions: 6, survival: wellFed }))).w;
    check(surplus.nutrition.reserve > 0, "Eating in the sampled well-fed band may add surplus");
    const automatic = copy(cfg);
    automatic.settings.nutrition.mode = "auto";
    const fallback = (await both(base("cbbe", "advance", { config: automatic, state: start.state, day: 7 }))).w;
    equal(
      fallback.nutrition.source,
      "standalone",
      "Auto selects standalone when the optional provider is absent"
    );
    const broken = (
      await both(
        base("cbbe", "advance", {
          config: automatic,
          state: start.state,
          day: 7,
          survival: { available: false, enabled: true, hunger: 0 },
        })
      )
    ).w;
    equal(
      broken.nutrition.source,
      "unavailable",
      "An enabled but unavailable provider never falls back to duplicate hunger"
    );
    equal(
      broken.nutrition.reserve,
      0,
      "Broken enabled provider preserves nutrition while fitness still advances"
    );
    check(
      broken.regions.legs.condition < 0,
      "Unavailable nutrition does not stop unrelated fitness simulation"
    );
    const unknownMode = (
      await both(
        base("cbbe", "advance", {
          config: automatic,
          state: start.state,
          day: 7,
          survival: { available: false, enabled: false, modeKnown: false, hunger: 0 },
        })
      )
    ).w;
    equal(
      unknownMode.nutrition.source,
      "unavailable",
      "Loaded provider with an unreadable enabled flag never becomes standalone"
    );
    equal(unknownMode.nutrition.reserve, 0, "Unknown provider mode cannot charge an invented food balance");
  });
  await test("legacy LPST state migrates across both consumers without inventing nutrition history", async () => {
    const current = (await both(base("himbo", "initial", { day: 12.5 }))).w;
    const bytes = Buffer.from(current.state.slice(0, 172));
    bytes.writeUInt32LE(1, 4);
    bytes.writeUInt32LE(160, 8);
    let checksum = 2166136261;
    for (const value of bytes) checksum = Math.imul(checksum ^ value, 16777619) >>> 0;
    const suffix = Buffer.alloc(4);
    suffix.writeUInt32LE(checksum);
    const legacy = [...Buffer.concat([bytes, suffix])];
    equal(legacy.length, 176, "Constructed schema1 codec fixture");
    const migrated = (await both(base("himbo", "decode", { state: legacy }))).w;
    equal(
      migrated.state,
      current.state,
      "Migration preserves muscle fields and initializes neutral nutrition at save time"
    );
    equal(migrated.nutrition.reserve, 0, "No invented prior food balance");
    equal(migrated.nutrition.day, 12.5, "Migration anchors the nutrition clock to the original save");
  });
};
