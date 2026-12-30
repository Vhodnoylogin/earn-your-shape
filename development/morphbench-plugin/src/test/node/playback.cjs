/* Deterministic tests using the packaged simulation. No renderer or game. */
"use strict";
const assert = require("node:assert/strict");
const path = require("node:path");
const {performance} = require("node:perf_hooks");
const folder = path.resolve(process.argv[2] || "target/plugin");
const load = name => require(path.join(folder, name + ".js"));
const {Kernel, Simulation} = load("workbench");
const sequence = load("sequence");
const animation = load("ui/playback");
const files = load("ui/files");
const program = load("ui/program");
load("catalog");
const {settings, profiles, source} = globalThis.LivingPhysiqueCatalog;
const survival = {enabled: false, available: false, hunger: 0, wellFedThreshold: .2};
const initial = {settings, profiles};
const plan = {steps: sequence.example, cycles: 30, survival};
const signal = new AbortController().signal;
const pair = {epoch: 0, resource: null, applied: null};
const tick = () => Promise.resolve();
globalThis.requestAnimationFrame = callback => setImmediate(() => callback(performance.now()));

async function timelines() {
  const frames = [
    {day: 0, morphs: {A: 0}}, {day: 20, morphs: {A: -1}},
    {day: 40, morphs: {B: 1}}, {day: 90, morphs: {B: 1}}
  ];
  const curve = animation.timeline(frames);
  assert.equal(curve.sample(-1), frames[0]);
  assert.equal(curve.sample(1), frames.at(-1));
  assert.equal(curve.changed, true);
  assert.equal(animation.timeline([frames[0], frames[0]]).changed, false);
  assert.throws(() => animation.timeline([frames[0]]));
  let last = -1, low = 0;
  for (let i = 0; i <= 1000; ++i) {
    const {day, morphs} = curve.sample(i / 1000);
    assert.ok(day >= last && day <= 90);
    last = day;
    for (const n of Object.values(morphs)) assert.ok(n >= -1 && n <= 1);
    low = Math.min(low, morphs.A ?? 0);
  }
  assert.ok(low < -.99, "a reversal should be visible even when the final shape lacks A");
  for (const delay of [13, 100, 700]) {
    let clock = 0, busy = false;
    const result = await animation.play(curve, async () => {
      assert.ok(!busy, "never overlap writes");
      busy = true;
      await tick();
      clock += delay;
      busy = false;
    }, signal, {clock: () => clock, next: async () => { clock += 17; }});
    assert.equal(result, frames.at(-1));
    assert.ok(clock >= animation.duration && clock < animation.duration + delay + 18);
  }
  assert.equal(await animation.play(curve, assert.fail, signal, {skip: () => true}), frames.at(-1));
  const stop = new AbortController();
  await assert.rejects(animation.play(curve, () => stop.abort(), stop.signal, {next: tick}), {name: "AbortError"});
}

async function compare(kernel) {
  let verified = 0;
  for (const profile of profiles.filter(p => p.supported)) {
    for (const mode of ["off", "standalone", "survival", "auto"]) {
      const config = structuredClone(initial);
      config.settings.nutrition.mode = mode;
      const list = {steps: [...sequence.example, {kind: "food", quantity: 5},
        {kind: "travel", quantity: 24 * 60, mounted: false}, {kind: "travel", quantity: 36 * 60, mounted: true},
        {kind: "wait", quantity: 1440 * 12.25}, {kind: "activity", activity: "melee", unit: "events", quantity: 23}],
        cycles: 3, survival: {...survival, enabled: true, available: true}};
      const manual = sequence.prepare(kernel, config, profile.id, list);
      const direct = manual.simulation;
      for (const {op, ...args} of manual.steps) direct.act(op, args);
      assert.deepEqual(sequence.replay(kernel, config, profile.id, list).result, direct.result);
      const {simulation, track} = await animation.calculate(sequence.prepare(kernel, config, profile.id, list), signal);
      assert.deepEqual(simulation.scenario, direct.scenario);
      assert.deepEqual(simulation.trace, direct.trace);
      assert.deepEqual(simulation.result, direct.result);
      assert.deepEqual(track.sample(1).morphs, direct.result.morphs);
      assert.equal(track.sample(1).day, direct.result.day);
      assert.deepEqual(track.sample(0).morphs, new Simulation(kernel, config, profile.id).result.morphs);
      const report = files.report(simulation, list, null, pair, source, "");
      assert.deepEqual(files.read(report, direct).simulation.result, direct.result);
      ++verified;
    }
  }
  return verified;
}

async function boundary(kernel) {
  const prepare = list => sequence.prepare(kernel, initial, "himbo", list);
  for (const cycles of [-1, 0, .9, 2049, NaN]) assert.throws(() => prepare({...plan, cycles}));
  assert.throws(() => prepare({...plan, cycles: 1025}), /2048/);
  const cancel = new AbortController();
  cancel.abort();
  await assert.rejects(animation.calculate(prepare(plan), cancel.signal), {name: "AbortError"});
  const max = {...plan, cycles: 1024};
  const started = performance.now();
  const {simulation} = await animation.calculate(prepare(max), signal);
  const ms = Math.round(performance.now() - started);
  assert.equal(simulation.scenario.steps.length, 2048);
  assert.equal(simulation.result.day, 1024);
  const report = files.report(simulation, max, null, pair, source, "");
  const size = Buffer.byteLength(files.json(report));
  assert.ok(size <= 4194304, "the report needs to fit the import limit");
  const download = files.downloadText(report, 1048576);
  const downloaded = JSON.parse(download);
  const downloadBytes = Buffer.byteLength(download);
  assert.ok(downloadBytes <= 1048576, "long lists fit the default host download limit");
  assert.deepEqual(downloaded.scenario, simulation.scenario);
  assert.deepEqual(downloaded.interactionSequence, max);
  assert.deepEqual(files.read(downloaded, simulation).simulation.result, simulation.result);
  const broken = structuredClone(report);
  broken.interactionSequence.cycles = 2;
  assert.throws(() => files.read(broken, simulation), /состоянию/);
  const old = new Simulation(kernel, initial, "himbo").snapshot(source);
  old.previewMode = "calibration";
  old.previewScenario = {activity: "swim", days: 12, rest: 5, units: 600, food: 0, survival};
  assert.deepEqual(files.read(old, simulation).simulation.result,
    program.replay(kernel, initial, "himbo", old.previewScenario).result);
  return {operations: simulation.scenario.steps.length, calculationMs: ms, reportBytes: size, downloadBytes};
}

async function exportsTest() {
  const items = files.entriesFor(initial);
  const prefix = "SKSE/Plugins/LivingPhysique/";
  assert.deepEqual(items.map(item => item.path).sort(), ["settings.json", "profiles/himbo.json",
    "profiles/3ba.json", "profiles/cbbe.json", "profiles/bhunp.json"].map(name => prefix + name).sort());
  for (const item of items) {
    assert.ok(item.data instanceof ArrayBuffer);
    const data = JSON.parse(new TextDecoder().decode(item.data));
    assert.deepEqual(data, item.path.endsWith("settings.json") ? settings : profiles.find(p => p.id === data.id));
  }
  for (const id of ["", "/invalid", "..", "bad\\path", "CON", "NUL.txt", "A:*", "abc ", "a.", "a".repeat(300)]) {
    assert.throws(() => files.filename(id));
  }
  assert.throws(() => files.entriesFor({settings, profiles: [...profiles, {id: "HIMBO", supported: true}]}));
  const sim = {config: initial, describe() {}};
  await assert.rejects(files.exportMatrix({request: assert.fail}, {capabilities: []}, sim), /ZIP/);
  const host = {capabilities: ["exports.prepareZip"]};
  await assert.rejects(files.exportMatrix({request: async () => ({prepared: false})}, host, sim), /MorphBench/);
}

(async () => {
  const kernel = await Kernel.create(load("kernel"));
  await timelines();
  await exportsTest();
  const comparisons = await compare(kernel);
  const limit = await boundary(kernel);
  console.log(JSON.stringify({passed: true, comparisons, limit}));
})().catch(error => {
  console.error(error.stack);
  process.exitCode = 1;
});
