/* Use the installed frame and the public MorphBench SDK. Capture only the
 * control panel if explicitly requested, never the model canvases. */
"use strict";
const assert = require("node:assert/strict");
const path = require("node:path");
const worldProjection = require("./world-projection.cjs");
const active = map => Object.fromEntries(Object.entries(map).filter(([, amount]) => amount !== 0));

// Invert the projection at the receiving view. For a correlated pair the
// actual target pan must be exactly the nearest SDK float to the ideal shift.
function aligned(projections, from) {
  const source = projections[from], target = projections[1 - from];
  return target.pan.every((value, i) => value === Math.fround(
    target.projectedOrigin[i] + value - source.projectedOrigin[i]));
}

async function cameras(sdk, ids) {
  const snapshot = await sdk("previews.snapshot", {previews: ids, include: ["geometry", "view"]});
  const surfaces = snapshot.previews.map(row => row.shapes);
  const observations = [];
  // Use each side as a driver. The host notifies the add-on through its
  // view event for scripted changes as well as gestures.
  for (const [from, view] of [[0, {zoom: 1.71, pan: [2, -4]}],
      [1, {yaw: 43, pitch: -9, zoom: 1.33, pan: [-3, 6]}]]) {
    await sdk("previews.view.set", {preview: ids[from], ...view});
    let projections;
    for (let attempt = 0; attempt < 50; attempt++) {
      const states = await Promise.all(ids.map(preview => sdk("previews.view.get", {preview})));
      projections = states.map(({state}, i) => worldProjection(surfaces[i], state));
      const [a, b] = projections;
      if (a.yaw === b.yaw && a.pitch === b.pitch && Math.abs(a.scale - b.scale) < 1e-10 &&
          aligned(projections, from)) break;
      await new Promise(resolve => setTimeout(resolve, 20));
    }
    const [a, b] = projections;
    assert.equal(a.yaw, b.yaw);
    assert.equal(a.pitch, b.pitch);
    assert.ok(Math.abs(projections[from].zoom - view.zoom) < 1e-9);
    assert.ok(Math.abs(a.scale - b.scale) < 1e-10, JSON.stringify(projections));
    assert.ok(aligned(projections, from), JSON.stringify(projections));
    observations.push(projections);
  }
  return observations;
}

module.exports = async function studio({frame, iframe, sdk, click, select, idle, catalog, panelPath}) {
  const report = {profiles: {}, layouts: []};
  const ui = id => frame.locator("#" + id);
  async function panel(name, top) {
    await frame.evaluate(top => {
      if (top) document.getElementById(top).scrollIntoView({block: "start"});
      else scrollTo(0, 0);
    }, top);
    const layout = await frame.evaluate(() => ({
      width: document.documentElement.clientWidth, scroll: document.documentElement.scrollWidth
    }));
    report.layouts.push({name, ...layout});
    assert.ok(layout.scroll <= layout.width + 1, name + " overflows the sidebar");
    if (panelPath) await iframe.screenshot({path: path.join(panelPath, name + ".png")});
  }
  async function inspectLayout(name, top) {
    await panel(name, top);
    const page = frame.page(), size = page.viewportSize();
    try {
      await page.setViewportSize({width: 1120, height: 900});
      await frame.waitForFunction(() => innerWidth < 630);
      await panel(name + "-narrow", top);
    } finally {
      await page.setViewportSize(size);
      await frame.waitForFunction(() => innerWidth >= 630);
    }
  }
  async function snapshot() {
    await click("export"); // flush pending slider writes
    return JSON.parse(await ui("report").inputValue());
  }
  async function importReport(data, error = false) {
    await ui("importFile").setInputFiles({name: "studio.json", mimeType: "application/json",
      buffer: Buffer.from(JSON.stringify(data))});
    await idle(error);
  }
  const previews = async () => (await sdk("previews.list")).previews;
  const values = async preview => active((await sdk("previews.morphs.get", {preview})).values);
  async function paired(ids, data) {
    assert.deepEqual((await previews()).map(row => row.preview), ids);
    assert.deepEqual(await values(ids[0]), {});
    assert.deepEqual(await values(ids[1]), active(data.previewResult.morphs));
    assert.deepEqual(data.previewApplied, data.previewResult.morphs);
    assert.equal(data.result.day, 0);
    assert.equal(await ui("pairState").textContent(), "Пара открыта");
  }

  assert.equal(await ui("trainingTab").getAttribute("aria-selected"), "true");
  assert.equal(await frame.locator("[role=tabpanel]:visible").count(), 1);
  assert.equal(await ui("trainingDay").inputValue(), "14");
  assert.deepEqual(await previews(), []);
  await panel("training-closed");
  for (const [profile, model] of Object.entries(catalog)) {
    await select("profile", profile);
    await select("model", model);
    await click("open");
    const pair = await previews();
    assert.deepEqual(pair.map(row => row.name), [model, model]);
    const ids = pair.map(row => row.preview);
    assert.notEqual(ids[0], ids[1]);
    if (profile === "himbo") await inspectLayout("training-open");
    await click("armsPlan");
    await click("planA");
    await frame.locator('[data-day="14"]').click();
    await click("geometry");
    const archery = await snapshot();
    assert.equal(archery.previewMode, "training");
    assert.deepEqual(archery.training, {activity: "archery", day: 14});
    assert.equal(archery.previewResult.day, 14);
    assert.ok(archery.geometry.shapes.some(shape => shape.changed > 0));
    await paired(ids, archery);
    report.profiles[profile] = {names: pair.map(p => p.name),
      moved: archery.geometry.shapes.reduce((total, shape) => total + shape.changed, 0)};
    if (profile !== "himbo") {
      await click("sequenceTab");
      await click("sequenceClear");
      await click("sequenceExample");
      await click("sequenceRun");
      await paired(ids, await snapshot());
      await click("trainingTab");
      await paired(ids, await snapshot());
      await click("close");
      continue;
    }

    await panel("training-graph", "trainingPanel");
    report.camera = await cameras(sdk, ids);
    await click("front");
    await click("planB");
    const block = await snapshot();
    assert.equal(block.training.activity, "block");
    assert.notDeepEqual(block.previewResult.morphs, archery.previewResult.morphs);
    await paired(ids, block);

    await click("legsPlan");
    await frame.locator('[data-day="0"]').click();
    const neutral = await snapshot();
    assert.equal(neutral.training.activity, "walk");
    assert.deepEqual(active(neutral.previewResult.morphs), {});
    await paired(ids, neutral);
    await click("planB");
    const chart = ui("trainingPlot");
    const size = await chart.boundingBox();
    await chart.click({position: {x: size.width / 2, y: size.height / 2}});
    const atPeak = await snapshot();
    assert.deepEqual(atPeak.training, {activity: "sneak", day: 21});
    await paired(ids, atPeak);
    await click("sequenceTab");
    await click("sequenceClear");
    await click("sequenceProgram");
    const movement = frame.locator("#sequenceRows li").last();
    assert.equal(await movement.locator("[data-motion-unit]").inputValue(), "seconds");
    assert.equal(await movement.locator("[data-quantity]").inputValue(), "250");
    await click("sequenceRun");
    await paired(ids, atPeak);
    await click("trainingTab");
    await ui("trainingDay").evaluate(control => {
      for (const day of [1, 7, 2, 41, 3, 21, 42]) {
        control.value = String(day);
        control.dispatchEvent(new Event("input", {bubbles: true}));
      }
    });
    const rest = await snapshot();
    assert.equal(rest.previewResult.day, 42);
    assert.ok(rest.previewResult.regions.legs.condition < atPeak.previewResult.regions.legs.condition);
    await paired(ids, rest);
    await importReport(archery);
    assert.equal(await ui("trainingDay").inputValue(), "14");
    await paired(ids, await snapshot());
    await importReport({...archery, training: {activity: "archery", day: 43}}, true);
    await paired(ids, await snapshot());

    await ui("trainingTab").press("ArrowRight");
    await idle();
    assert.equal(await ui("sequenceTab").getAttribute("aria-selected"), "true");
    const rows = frame.locator("#sequenceRows li");
    assert.equal(await rows.count(), 0);
    await paired(ids, await snapshot());
    await click("sequenceProgram");
    assert.equal(await rows.count(), 2);
    assert.equal(await ui("sequenceCycles").inputValue(), "14");
    assert.equal(await ui("sequenceProgram").isVisible(), false);
    await click("sequenceRun");
    await paired(ids, archery);
    await click("sequenceClear");
    await click("sequenceAdd");
    await rows.first().locator("[data-action]").selectOption("activity/archery");
    await rows.first().locator("[data-quantity]").fill("48");
    await click("sequenceWait");
    assert.equal(await rows.last().locator("[data-wait-unit]").inputValue(), "1440");
    await rows.last().getByRole("button", {name: "Переместить шаг выше"}).click();
    await rows.first().getByRole("button", {name: "Скопировать шаг"}).click();
    assert.equal(await rows.count(), 3);
    await rows.nth(1).getByRole("button", {name: "Удалить шаг"}).click();
    await ui("sequenceCycles").fill("14");
    await click("sequenceRun");
    const repeated = await snapshot();
    assert.equal(repeated.interactionSequence.cycles, 14);
    assert.equal(repeated.interactionReplay.steps.length, 28);
    assert.deepEqual(repeated.previewResult.morphs, archery.previewResult.morphs);
    await paired(ids, repeated);
    await inspectLayout("queue", "interactionSequence");
    await click("sequenceFood");
    await rows.first().locator("[data-wait-unit]").selectOption("60");
    await rows.first().locator("[data-quantity]").fill("12");
    await ui("sequenceCycles").fill("2");
    await click("sequenceRun");
    const edited = await snapshot();
    assert.equal(edited.previewResult.day, 1);
    assert.equal(edited.interactionSequence.steps[0].quantity, 720);
    assert.equal(edited.interactionSequence.steps.at(-1).kind, "food");
    await paired(ids, edited);
    await ui("sequenceCycles").fill("1000");
    await click("sequenceRun", true);
    assert.match(await ui("sequenceStatus").textContent(), /2048/);
    await paired(ids, await snapshot());
    await click("sequenceClear");
    await paired(ids, neutral);
    assert.equal(await rows.count(), 0);
    await importReport(repeated);
    assert.equal(await ui("sequenceCycles").inputValue(), "14");
    assert.equal(await rows.count(), 2);
    await paired(ids, await snapshot());
    await click("trainingTab");
    await paired(ids, archery);
    await click("sequenceTab");
    await paired(ids, repeated);
    await click("trainingTab");
    await click("close");
    assert.deepEqual(await previews(), []);
  }
  return report;
};
