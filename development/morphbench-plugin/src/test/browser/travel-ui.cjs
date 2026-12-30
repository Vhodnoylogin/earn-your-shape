"use strict";
const assert = require("node:assert/strict");

// Run inside a private host with a stock HIMBO high-weight mesh and TRI.
module.exports = async function travel({ui, nativeDownload, runList, snapshot, check}) {
  await ui.mode("off");
  const rates = ui.field("travelInactivityPercent");
  assert.deepEqual(await rates.locator("option").evaluateAll(items => items.map(el => el.value)),
    ["0", "25", "50", "100"]);
  assert.equal(await rates.inputValue(), "25");
  const meshes = await ui.field("model").locator("option").evaluateAll(items => items.map(el => el.value));
  const body = meshes.find(name => /(?:^|[\\/])malebody_1\.nif$/i.test(name));
  assert.ok(body, "A HIMBO malebody_1.nif catalog entry is required");
  await ui.select("model", body);
  for (const rate of [25, 0, 50, 100]) {
    await ui.tab("matrix");
    await rates.selectOption(String(rate));
    await ui.ready();
    const config = await nativeDownload("exportSettings", "settings.json", "travel-" + rate + ".json");
    assert.equal(config.travelInactivityPercent, rate);
    const readings = [];
    for (const kind of ["foot", "ride"]) {
      await runList([["travel/" + kind, 48]]);
      const data = await snapshot("travel-" + rate + "-" + kind);
      assert.equal(data.config.settings.travelInactivityPercent, rate);
      assert.equal(data.result.day, 2);
      const pair = (await ui.sdk("previews.list")).previews;
      assert.equal(pair.length, 2);
      const values = await Promise.all(pair.map(p => ui.sdk("previews.morphs.get", {preview:p.preview})));
      assert.deepEqual(values[0].values, {});
      const active = obj => Object.fromEntries(Object.entries(obj).filter(([, value]) => value !== 0));
      assert.deepEqual(active(values[1].values), active(data.previewResult.morphs));
      const {legs, core, arms} = data.result.regions;
      readings.push({legs: legs.condition, core: core.condition, arms: arms.condition});
    }
    const [foot, ride] = readings;
    assert.equal(foot.arms, ride.arms);
    assert.ok(foot.legs > ride.legs && foot.core > ride.core);
    assert.equal(ride.legs, ride.arms);
    if (rate === 100) assert.ok(ride.legs < 0);
    else assert.equal(ride.legs, 0);
    check("Both 48-hour trips and exported " + rate + "%", {foot, ride, body});
  }
  await ui.tab("simulation");
  await ui.click("close");
};
