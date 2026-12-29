// Read the actual import text on stdin. Only the released editor evaluates the profiles.
"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const editor = path.resolve(process.argv[2]);
const { Kernel, Simulation } = require(path.join(editor, "workbench.js"));
require(path.join(editor, "catalog.js"));

async function verify(data) {
  const kernel = await Kernel.create(require(path.join(editor, "kernel.js")));
  const base = globalThis.LivingPhysiqueCatalog;
  const sim = new Simulation(kernel, base, "himbo");
  sim.import(data);
  assert.deepEqual(sim.config.settings, base.settings);
  assert.deepEqual(sim.config.profiles.slice(0, base.profiles.length), base.profiles);
  assert.equal(sim.config.profiles.length, base.profiles.length + 3);
  assert.equal(sim.profile, "himbo-regional");
  assert.equal(data.previewMode, "calibration");
  assert.deepEqual(data.previewScenario, { activity: "swim", days: 30, units: 600, food: 0, rest: 0 });
  const { days, activity, units } = data.previewScenario;
  for (let day = 1; day <= days; day++) sim.act("activity", { day, activity, units });
  assert.equal(sim.result.nutrition.source, "off");
  const state = sim.result.state;
  for (const id of ["himbo", "cbbe", "3ba"]) {
    sim.setProfile(id);
    const before = sim.result;
    sim.setProfile(id + "-regional");
    assert.deepEqual(sim.result.state, state);
    assert.deepEqual(sim.result.regions, before.regions);
    const outputs = sim.result.morphs;
    for (const [name, value] of Object.entries(before.morphs)) assert.equal(outputs[name], value);
    const names = sim.describe().morphMatrix.rows.map(row => row.name);
    assert.deepEqual(names.sort(), Object.keys(outputs).sort());
    const extras = names.filter(name => !Object.hasOwn(before.morphs, name));
    assert.deepEqual(extras, id === "himbo" ? ["ArmsBrachio", "ArmsDeltsUpper"] : ["MuscleMoreArms_v2"]);
    assert.ok(extras.every(key => outputs[key] > 0));
    console.log(sim.profile, extras.map(k => k + "=" + outputs[k].toFixed(6)).join(" "));
  }
}

verify(JSON.parse(fs.readFileSync(0, "utf8"))).catch(error => {
  console.error(error.message.slice(0, 500));
  process.exitCode = 1;
});
