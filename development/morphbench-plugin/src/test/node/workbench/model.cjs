"use strict";
const assert = require("node:assert/strict");
const { report, test, check, equal, copy, numericCompare } = require("../support/checks.cjs");

module.exports = async function model({ Simulation, config, kernel, base, both, native, wasm, invalid }) {
  await test("shared signed matrices and action diagnostics", async () => {
    const description = (await both(base("cbbe", "describe"))).w;
    equal(
      description.regionOrder,
      ["arms", "shoulders", "chest", "core", "back", "legs"],
      "Matrix columns have an explicit canonical order"
    );
    equal(description.clock.activityAdvancesTime, false, "Activity quantities never imply wall-clock time");
    const arms = description.morphMatrix.rows.find(row => row.name === "Arms");
    check(arms.above[0] < 0 && arms.below[0] > 0, "Signed matrix retains inverse CBBE Arms polarity");
    const run = description.activityMatrix.rows.find(row => row.activity === "run");
    equal(run.unit, "realSeconds", "Locomotion uses measured seconds");
    equal(run.perUnit[5], 0.003, "Matrix exposes real native regional load");
    const sim = new Simulation(kernel, config, "cbbe"),
      before = copy(sim.snapshot(report.inputs.source));
    const preview = sim.call("activity", { day: 0, activity: "run", units: 10000 });
    equal(sim.snapshot(report.inputs.source), before, "Dry-run leaves encoded state and trace unchanged");
    equal(preview.effects.regions.legs.acceptedLoad, 1, "Accepted load respects regional quota");
    check(preview.effects.regions.legs.cappedLoad > 0, "Excess matrix demand is reported separately");
    const committed = sim.act("activity", { day: 0, activity: "run", units: 10000 });
    equal(committed.state, preview.state, "Prediction and committed C++ action produce the same state");
    const exhausted = sim.call("activity", { day: 0, activity: "run", units: 10000 });
    equal(exhausted.effects.regions.legs.acceptedLoad, 0, "Preview exposes exhausted daily quota");
    const renewed = sim.call("activity", { day: 1, activity: "run", units: 10000 });
    equal(renewed.effects.regions.legs.acceptedLoad, 1, "Preview includes midnight quota reset");
  });
  for (const profile of config.profiles.filter(item => item.supported)) {
    await test(profile.id + ": training, quota, grace, mixed regions and decline", async () => {
      let { n, w } = await both(base(profile.id, "initial", { day: 10 }));
      equal(
        Object.values(w.morphs).every(value => value === 0),
        true,
        "Initial owned morphs are zero"
      );
      const initial = copy(w);
      ({ n, w } = await both(base(profile.id, "advance", { state: n.state, day: 11 })));
      check(
        Object.values(w.regions).every(region => region.condition === 0),
        "Exact grace boundary has no decline"
      );
      ({ n, w } = await both(
        base(profile.id, "activity", { state: n.state, day: 11, activity: "run", units: 10000 })
      ));
      check(w.regions.legs.condition > 0, "Running trains legs");
      equal(w.regions.arms.condition, 0, "Running leaves arm condition unchanged at grace boundary");
      const capped = w.regions.legs.condition;
      ({ n, w } = await both(
        base(profile.id, "activity", { state: n.state, day: 11, activity: "run", units: 10000 })
      ));
      equal(w.regions.legs.condition, capped, "Repeated same-day load is capped");
      equal(w.regions.legs.dailyLoad, config.settings.rules.dailyLimit, "Regional daily quota reached");
      ({ n, w } = await both(
        base(profile.id, "activity", { state: n.state, day: 11.75, activity: "run", units: 1 })
      ));
      equal(w.regions.legs.lastActiveDay, 11.75, "Positive capped activity refreshes grace");
      for (let day = 12; day <= 40; day++) {
        for (const activity of ["run", "melee", "archery", "block", "swim", "powerAttack"]) {
          const request = base(profile.id, "activity", { state: n.state, day, activity, units: 500 });
          ({ n, w } = await both(request));
        }
      }
      check(
        Object.values(w.regions).every(region => region.condition > 0),
        "Mixed training develops every region"
      );
      const nativeRest = await native.request(base(profile.id, "advance", { state: n.state, day: 200 }));
      const wasmRest = wasm(base(profile.id, "advance", { state: w.state, day: 200 }));
      numericCompare(nativeRest, wasmRest);
      n = nativeRest;
      w = wasmRest;
      check(
        Object.values(w.regions).every(region => region.condition < 0),
        "Long inactivity can decline below starting shape"
      );
      check(
        Object.values(w.regions).every(region => region.condition >= -1 && region.condition <= 1),
        "Condition bounds hold"
      );
      for (const op of ["evaluate", "encode", "decode"]) {
        const nr = await native.request(base(profile.id, op, { state: n.state })),
          wr = wasm(base(profile.id, op, { state: w.state }));
        equal(nr.state, n.state, "Native state codec exact roundtrip");
        equal(wr.state, w.state, "WASM state codec exact roundtrip");
        numericCompare(nr, wr);
      }
      const crossNative = await native.request(base(profile.id, "decode", { state: w.state }));
      const crossWasm = wasm(base(profile.id, "decode", { state: n.state }));
      equal(crossNative.state, w.state, "Native reads exact WASM LPST bytes");
      equal(crossWasm.state, n.state, "WASM reads exact native LPST bytes");
      numericCompare(crossNative, { ...w, effects: null });
      numericCompare(crossWasm, { ...n, effects: null });
      await invalid(base(profile.id, "advance", { state: initial.state, day: 9 }));
      await invalid(
        base(profile.id, "activity", { state: initial.state, day: 10, activity: "missing", units: 1 })
      );
      for (const units of [-1, 0, 10001])
        await invalid(base(profile.id, "activity", { state: initial.state, day: 10, activity: "run", units }));
    });
  }
  await test("all LPST byte flips and every truncated prefix rejected", async () => {
    const { n } = await both(base("himbo", "initial", { day: 1 }));
    for (let index = 0; index < n.state.length; index++) {
      const bytes = n.state.slice();
      bytes[index] ^= 1;
      await invalid(base("himbo", "decode", { state: bytes }));
      await invalid(base("himbo", "decode", { state: n.state.slice(0, index) }));
    }
    for (const value of [-1, 256, 0.5, "0", null]) {
      const bytes = n.state.slice();
      bytes[30] = value;
      await invalid(base("himbo", "decode", { state: bytes }));
    }
  });
  await test("configuration failures remain atomic in Simulation", async () => {
    const simulation = new Simulation(kernel, config, "himbo"),
      snapshot = copy(simulation.snapshot(report.inputs.source));
    ++report.assertions;
    assert.throws(() => simulation.act("activity", { day: 0, activity: "run", units: -1 }));
    equal(
      simulation.snapshot(report.inputs.source),
      snapshot,
      "Invalid action leaves state and trace unchanged"
    );
    ++report.assertions;
    assert.throws(() => simulation.setProfile("unp"));
    equal(
      simulation.snapshot(report.inputs.source),
      snapshot,
      "Unsupported profile leaves state/profile unchanged"
    );
    const bad = copy(config);
    bad.settings.rules.gain.armz = 1;
    ++report.assertions;
    assert.throws(() => simulation.import(bad));
    equal(simulation.snapshot(report.inputs.source), snapshot, "Invalid configuration import is atomic");
    const duplicate = copy(config);
    duplicate.profiles.push(copy(duplicate.profiles[0]));
    await invalid(base("himbo", "initial", { day: 0, config: duplicate }));
    await invalid(base("unp", "initial", { day: 0 }));
    const unsupported = copy(config);
    unsupported.settings.femaleProfile = "unp";
    await invalid(base("himbo", "initial", { day: 0, config: unsupported }));
    const disabled = copy(config);
    disabled.settings.enabled = false;
    await invalid(base("himbo", "initial", { day: 0, config: disabled }));
    simulation.act("activity", { day: 0, activity: "run", units: 100 });
    const trained = simulation.snapshot(report.inputs.source);
    simulation.import(trained);
    equal(simulation.result.state, trained.state, "Actual snapshot import restores encoded state");
    equal(simulation.profile, trained.profile, "Actual snapshot import restores profile");
  });
    await test("all grouped step results match individual requests on both runtimes", async () => {
      const survival = {enabled:true, available:true, hunger:.3, wellFedThreshold:.2};
      const cfg = copy(config);
      cfg.settings.nutrition.mode = "survival";
      for (const {id: profile} of cfg.profiles.filter(profile => profile.supported)) {
        const input = {schema: 1, config: cfg, profile};
        const state = (await both({...input, op: "initial", day: 0})).w.state;
        const steps = Array.from({length: 16}, (_, i) => ({...[
          {op:"advance"}, {op:"activity", activity:"swim", units:600}, {op:"feed", portions:2},
          {op:"activity", activity:"powerAttack", units:27}
        ][i % 4], day: i / 3, survival}));
        const group = (await both({...input, op:"sequence", steps, state})).w;
        let last = state;
        for (const [i, step] of steps.entries()) {
          const single = (await both({...input, ...step, state: last})).w;
          equal(group.results[i], single, "Each prefix has its exact state, morphs, loads and effects");
          last = single.state;
        }
        for (const rejected of [[], [...steps, steps.at(-1)], [{op:"initial", day:0}],
            [steps[0], {...steps[1], state}], [steps[2], {...steps[0], day:0}]]) {
          await invalid({...input, op:"sequence", state, steps:rejected});
        }
      }
    });
};
