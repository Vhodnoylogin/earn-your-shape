/* Check the shipped C++/WASM study against independent native trajectories.
 * No body meshes, game, running host or recorded progress are needed. */
"use strict";
const assert = require("node:assert/strict");
const path = require("node:path");
const fs = require("node:fs");
const root = path.resolve(process.argv[2]);
const {Kernel, Simulation} = require(path.join(root, "workbench.js"));
const training = require(path.join(root, "training.js"));
const {replay} = require(path.join(root, "sequence.js"));
const {Timeline} = require(path.join(root, "studio.js"));
require(path.join(root, "catalog.js"));
const {settings, profiles} = globalThis.LivingPhysiqueCatalog;
const config = {settings, profiles};
const survival = {available: false, enabled: false, hunger: 0, wellFedThreshold: .2};

function checkReference(kernel, curves) {
  const study = new training.Study(kernel);
  let frames = 0;
  assert.deepEqual(Object.keys(curves).sort(), ["3ba", "cbbe", "himbo"]);
  for (const [family, plans] of Object.entries(curves)) {
    assert.deepEqual(Object.keys(plans).sort(), ["archery", "block", "sneak", "walk"]);
    for (const [activity, {names, days}] of Object.entries(plans)) {
      assert.equal(days.length, 43);
      const regions = ["archery", "block"].includes(activity)
        ? ["arms", "biceps", "triceps", "forearms"] : ["legs", "calves", "glutes"];
      for (const [day, expected] of days.entries()) {
        const current = study.at(config, family, {activity, day});
        assert.deepEqual([current.area, ...current.muscles], regions);
        for (const key of names) assert.ok(current.morphs.includes(key));
        assert.ok(current.projected.length > 0);
        assert.equal(current.result.day, day);
        assert.equal(current.trace.length, day + 1);
        const event = current.trace.at(-1);
        assert.equal(event.op, !day ? "initial" : day <= 21 ? "activity" : "advance");
        if (event.op === "activity") assert.equal(event.activity, activity);
        for (const [i, name] of regions.entries()) {
          assert.ok(Math.abs(current.result.regions[name].condition - expected.condition[i]) <= 2e-12,
            [family, activity, day, name].join("/"));
        }
        assert.deepEqual(names.map(name => current.result.morphs[name]), expected.slider);
        if ([0, 1, 14, 21, 22, 42].includes(day)) {
          const unit = regions[0] === "legs" ? "realSeconds" : "events";
          const queue = training.asQueue({activity, day}, unit);
          const transferred = replay(kernel, config, family, {...queue, survival});
          assert.equal(transferred.result.day, day);
          assert.deepEqual(transferred.result.morphs, current.result.morphs, [family, activity, day].join("/"));
          for (const key of regions) {
            assert.ok(Math.abs(transferred.result.regions[key].condition - current.result.regions[key].condition) <= 2e-12);
          }
        }
        frames++;
      }
    }
  }
  assert.equal(frames, 516);
  return frames;
}

function checkScenarios(kernel) {
  const study = new training.Study(kernel);
  const before = structuredClone(config);
  const first = study.at(config, "himbo", training.initial);
  const second = study.at(config, "himbo", {activity: "block", day: 0});
  assert.equal(first.programs, second.programs);
  assert.equal(first.result.day, 14);
  assert.equal(second.result.day, 0);
  assert.deepEqual(second.result.morphs, new Simulation(kernel, config, "himbo").result.morphs);
  const fresh = structuredClone(config);
  fresh.settings.nutrition.mode = "standalone";
  const other = study.at(fresh, "himbo", training.initial);
  assert.notEqual(first.programs, other.programs);
  assert.equal(fresh.settings.nutrition.mode, "standalone");
  assert.equal(other.result.nutrition.source, "off");
  assert.deepEqual(first.result.morphs, other.result.morphs);
  fresh.settings.rules.gain.arms = .18;
  const edited = study.at(structuredClone(fresh), "himbo", training.initial);
  assert.notDeepEqual(edited.result.morphs, first.result.morphs);
  assert.deepEqual(study.at(config, "bhunp", training.initial).muscles, []);
  for (const bad of [null, {}, {day: 1, activity: "run"}, ...[-1, 43, 2.5, "14"].map(day => ({day, activity: "archery"}))]) {
    assert.throws(() => training.selection(bad));
  }
  const partial = structuredClone(config);
  delete partial.settings.activities.archery;
  assert.equal(training.supports(partial, "arms"), false);
  assert.equal(training.supports(partial, "legs"), true);
  assert.throws(() => study.at(partial, "himbo", training.initial));
  const wait = {kind: "wait", quantity: 1440};
  const archery = {kind: "activity", activity: "archery", quantity: 48, unit: "events"};
  function run(steps, cycles) { return replay(kernel, config, "himbo", {steps, cycles, survival}); }
  const cycles = run([wait, archery], 14);
  assert.equal(cycles.result.day, 14);
  assert.equal(cycles.scenario.steps.length, 28);
  assert.deepEqual(cycles.result.morphs, first.result.morphs);
  assert.deepEqual(cycles.result.regions, first.result.regions);
  assert.deepEqual(cycles.result.state, run(Array(14).fill([wait, archery]).flat()).result.state);
  assert.notDeepEqual(cycles.result.state, run([archery, wait], 14).result.state);
  assert.equal(run([{kind: "wait", quantity: 90}], 2).result.day, .125);
  const walk = {kind: "activity", activity: "walk", quantity: 120, unit: "seconds"};
  assert.deepEqual(run([walk]).result.state, run([{...walk, quantity: 2, unit: "minutes"}]).result.state);
  assert.throws(() => run([{...archery, unit: "seconds"}]));
  assert.equal(run([{kind: "food", quantity: 2}], 3).scenario.steps.length, 6);
  assert.deepEqual(run([]).result.morphs, second.result.morphs);
  for (const count of [0, -1, null, 1.1, 2049, "4"]) assert.throws(() => run([wait], count));
  assert.throws(() => run([wait, archery], 1025), /2048/);
  assert.throws(() => run([{kind: "food", quantity: 2048}], 2), /2048/);
  assert.deepEqual(config, before);
}

async function checkTimeline() {
  let writes = 0, resolve, entered;
  const started = new Promise(done => { entered = done; });
  const blocked = new Promise(done => { resolve = done; });
  const errors = [];
  const timeline = new Timeline(async current => {
    if (!writes) {
      entered();
      await blocked;
      assert.equal(current(), false);
    }
    writes++;
  }, error => errors.push(error));
  timeline.request();
  const old = timeline.flush();
  await started;
  for (let i = 0; i < 25; i++) timeline.request();
  const last = timeline.flush();
  resolve();
  await Promise.all([old, last]);
  assert.equal(writes, 2);
  assert.deepEqual(errors, []);
}

(async () => {
  const kernel = await Kernel.create(require(path.join(root, "kernel.js")));
  const frames = checkReference(kernel, JSON.parse(fs.readFileSync(0, "utf8")));
  checkScenarios(kernel);
  await checkTimeline();
  console.log("Native training frames matched:", frames, "Queue, edits, profile switching and scrubbing passed.");
})().catch(error => { console.error(error); process.exitCode = 1; });
