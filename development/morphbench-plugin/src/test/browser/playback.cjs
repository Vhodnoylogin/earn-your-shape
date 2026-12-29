/* Verify real elapsed playback and read the live pair through the host SDK.
 * Avoid any clocks, frame hooks or morph writes from the test itself. */
"use strict";
const assert = require("node:assert/strict");

module.exports = async function playback(frame, ui, ids, report, page) {
  const {field, list, idle, snapshot, sdk} = ui;
  const values = async preview => (await sdk("previews.morphs.get", {preview})).values;
  const [left, right] = ids;
  const baseline = await values(left);
  const duration = require("../../main/web/ui/playback.js").duration;
  assert.equal(duration, 8000);
  report.playback = [];
  async function watch() {
    const requested = performance.now();
    await field("sequenceRun").click();
    await frame.waitForFunction(() => document.querySelector("#progress").value > 0 ||
      !document.body.hasAttribute("aria-busy"));
    assert.equal(await field("stop").isVisible(), true, await field("status").textContent());
    const start = performance.now();
    const firstProgress = await field("progress").evaluate(e => e.value);
    assert.ok(firstProgress < .25, "An intermediate frame must be observable");
    const samples = new Set();
    let lastProgress = firstProgress;
    while (await field("running").isVisible()) {
      const fraction = await field("progress").evaluate(e => e.value);
      assert.ok(fraction >= lastProgress && fraction <= 1);
      lastProgress = fraction;
      const [reference, result] = await Promise.all([values(left), values(right)]);
      assert.deepEqual(reference, baseline);
      if (fraction < 1) samples.add(JSON.stringify(result));
      assert.ok(performance.now() - start < duration + 5000, "Playback took too long");
      if (fraction === 1) break;
      await new Promise(resolve => setTimeout(resolve, 90));
    }
    const elapsed = Math.round(performance.now() - start + firstProgress * duration);
    assert.ok(Math.abs(elapsed - duration) < 1400, "Playback duration " + elapsed);
    assert.match(await idle(), /Симуляция завершена/);
    const committed = await snapshot();
    assert.ok(samples.size > 9, "Too few different values during playback " + samples.size);
    const final = await values(right);
    for (const [name, value] of Object.entries(committed.result.morphs)) assert.equal(final[name] || 0, value);
    assert.deepEqual(committed.previewApplied, committed.result.morphs);
    assert.deepEqual(baseline, await values(left));
    const preparation = Math.round(start - requested - firstProgress * duration);
    report.playback.push({operations: committed.scenario.steps.length, elapsed, preparation, distinctSamples: samples.size});
    return committed;
  }
  const trained = await watch();
  assert.equal(trained.result.day, 30);
  assert.equal(trained.scenario.steps.length, 60);
  await list([["activity/swim", 600]]);
  const short = await watch();
  assert.equal(short.result.day, 0);
  assert.equal(short.scenario.steps.length, 1);
  assert.ok(Math.abs(report.playback[0].elapsed - report.playback[1].elapsed) < 1400);
  // Cancelling a run should leave both the previously committed C++ result
  // and the actual SDK meshes in that result's shape.
  const previous = await values(right);
  await list([["wait/days", 120]]);
  await field("sequenceRun").click();
  await frame.waitForFunction(() => document.getElementById("progress").value > .21);
  assert.notDeepEqual(await values(right), previous);
  assert.equal(await field("matrixTab").evaluate(n => n.closest("nav").inert), true);
  await field("stop").click();
  assert.match(await idle(), /Остановлено/);
  assert.deepEqual(await values(right), previous);
  assert.deepEqual(await values(left), baseline);
  assert.deepEqual((await snapshot()).state, short.state);
  await list([["wait/days", 1], ["activity/swim", 600]], 1024);
  const max = await watch();
  assert.equal(max.scenario.steps.length, 2048);
  assert.equal(max.result.day, 1024);
  const pending = page.locator(".addon-export-controls");
  const event = page.waitForEvent("download");
  await pending.locator("button").first().click();
  const download = await event;
  assert.equal(download.suggestedFilename(), "EarnYourShape-workbench.json");
  const bytes = await require("node:fs/promises").readFile(await download.path());
  assert.ok(bytes.length <= (await sdk("host.info")).exportLimits.maxBytes);
  report.longReportBytes = bytes.length;
  assert.deepEqual(JSON.parse(bytes.toString("utf8")), max);
  await ui.importFile(max);
  const restored = await snapshot();
  assert.deepEqual(restored.state, max.state);
  assert.deepEqual(restored.scenario, max.scenario);
  await download.delete();
  return trained;
};
