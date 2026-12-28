// Compare only upper or lower limb channels. The exercises also train the
// torso differently, so a whole-body difference cannot isolate the effect.
"use strict";
const assert = require("node:assert/strict");

const plans = [
  {events: [["archery", 48], ["block", 70]], group: "arms", first: "biceps", second: "triceps",
   himbo: ["ArmsBiceps", "ArmsBicepsBack", "ArmsFore"], other: ["Arms", "MuscleArms", "ForearmSize"]},
  {events: [["walk", 700], ["sneak", 250]], group: "legs", first: "calves", second: "glutes",
   himbo: ["LegsCalfSize", "LegsGlutes"], other: ["CalfSize", "MuscleButt"]}
];
const skin = {himbo: ["HIMBO - Body HP", "HIMBO - Body"], cbbe: ["CBBE"], "3ba": ["3BA"]};

function difference(left, right) {
  assert.equal(left.length, right.length);
  assert.equal(left.length % 3, 0);
  let changed = 0, peak = 0;
  for (let i = 0; i < left.length; i += 3) {
    const distance = Math.hypot(left[i] - right[i], left[i + 1] - right[i + 1], left[i + 2] - right[i + 2]);
    assert.ok(Number.isFinite(distance));
    if (distance > 1e-5) ++changed;
    peak = Math.max(peak, distance);
  }
  assert.ok(changed > 0, "A different training history must change the selected body vertices");
  return {changed, peak, count: left.length / 3};
}

module.exports = async function regionalGeometry({profile, model, sdk, frame, click}) {
  assert.ok(Object.hasOwn(skin, profile));
  const {preview} = await sdk("previews.create", {name: model});
  const measurements = {};
  try {
    const scene = await sdk("previews.scene.get", {preview});
    const matches = scene.shapes.filter(item => skin[profile].includes(item.name));
    assert.equal(matches.length, 1, "Expected exactly one reference body in the selected model");
    const shape = matches[0].name;
    for (const plan of plans) {
      const positions = [], rows = [], settings = [];
      const channels = profile === "himbo" ? plan.himbo : plan.other;
      for (const [activity, units] of plan.events) {
        await click("reset");
        await frame.locator("#activity").selectOption(activity);
        await frame.locator("#units").fill(String(units));
        await frame.locator("#trainingDays").fill("14");
        await click("repeat");
        await click("export");
        const {result, state, config} = JSON.parse(await frame.locator("#report").inputValue());
        assert.equal(result.profile, profile);
        assert.equal(state.length, 336);
        assert.equal(result.day, 14);
        // A nominal arm output may also depend on shoulders. Re-run the
        // same activity with just its parent load in a detached request.
        // Do not change the editor, the actual profile or the workout.
        const controlled = await frame.evaluate(async ({config, profile, group, activity, units}) => {
          const kernel = await LivingPhysiqueWorkbench.Kernel.create(LivingPhysiqueModule);
          const action = config.settings.activities[activity];
          action.regions = {[group]: action.regions[group]};
          const request = {schema: 1, profile, config};
          let current = kernel.request({...request, op: "initial", day: 0});
          for (let day = 1; day <= 14; day++) {
            current = kernel.request({...request, op: "activity", day, state: current.state, activity, units});
          }
          return current;
        }, {config, profile, group: plan.group, activity, units});
        for (const [name, region] of Object.entries(controlled.regions)) {
          if ([plan.group, plan.first, plan.second].includes(name) ||
              (plan.group === "arms" && name === "forearms")) {
            assert.deepEqual(region, result.regions[name]);
          } else {
            assert.equal(region.dailyLoad, 0);
          }
        }
        rows.push(controlled.regions);
        const values = Object.fromEntries(channels.map(name => [name, controlled.morphs[name]]));
        assert.ok(Object.values(values).every(Number.isFinite));
        settings.push(values);
        await sdk("previews.morphs.reset", {preview});
        await sdk("previews.morphs.set", {preview, values});
        const confirmed = (await sdk("previews.morphs.get", {preview})).values;
        for (const k of new Set([...Object.keys(confirmed), ...channels]))
          assert.equal(confirmed[k] || 0, values[k] || 0);
        const geometry = await sdk("previews.geometry", {preview, shape});
        positions.push(geometry.vertices);
      }
      const [a,b] = rows;
      assert.ok(Math.abs(a[plan.group].condition - b[plan.group].condition) < 1e-12);
      assert.ok(a[plan.first].condition > b[plan.first].condition);
      assert.ok(a[plan.second].condition < b[plan.second].condition);
      measurements[plan.group] = {shape, settings, ...difference(...positions)};
    }
    return measurements;
  } finally {
    await sdk("previews.close", {preview});
    await click("reset");
  }
};
