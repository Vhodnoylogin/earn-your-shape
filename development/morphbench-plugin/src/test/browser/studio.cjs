/* Scenario tabs on the actual installed, sandboxed MorphBench add-on. */
"use strict";
const path = require("node:path");
const assert = require("node:assert/strict");
const {models, expand} = require("./paths.cjs");

const worldProjection = require("./world-projection.cjs");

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

module.exports = async function studio({args, page, frame, click, idle, snapshot, sdk, passed, report}) {
  const field = id => frame.locator("#" + id);
  const view = page.locator("iframe.addon-frame");
  const ready = async (valid = true) => {
    await frame.waitForFunction(valid => {
      const node = document.querySelector("#editorStatus");
      return node.dataset.pending !== "true" && node.dataset.valid === String(valid);
    }, valid, {timeout: 30000});
    await idle();
  };
  const checkLayout = async () => {
    const size = await frame.evaluate(() => ({
      width: document.documentElement.clientWidth, scroll: document.documentElement.scrollWidth
    }));
    assert.ok(size.scroll <= size.width, JSON.stringify(size));
    return size;
  };
  const capture = async name => {
    if (args.screenshots !== "on") return;
    if ((await sdk("host.info")).capabilities.includes("exports.cancel")) await sdk("exports.cancel");
    await frame.evaluate(() => window.scrollTo(0, 0));
    await page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
    const grid = await page.locator(".addon-preview-grid").boundingBox();
    const pane = await view.boundingBox();
    assert.ok(grid.width > 0 && pane.width > 0 && pane.x >= grid.x + grid.width - 1);
    await page.screenshot({
      path: path.join(args.output, name + ".png"),
      clip: {x: grid.x, y: grid.y, width: pane.x + pane.width - grid.x,
        height: Math.max(grid.height, pane.y - grid.y + pane.height)}
    });
  };

  const initial = await sdk("morphs.get");
  const expected = models(args);
  assert.equal(await field("trainingTab").getAttribute("aria-selected"), "true");
  assert.equal(await field("model").inputValue(), args.model || expected.himbo);
  assert.equal(await field("foodField").isVisible(), false);
  assert.equal(await field("interactionSequence").isVisible(), false);
  assert.equal(await field("manualPanel").isVisible(), false);
  await click("open");
  const handles = (await sdk("previews.list")).previews.map(p => p.preview);
  assert.equal(handles.length, 2);
  const left = () => sdk("previews.morphs.get", {preview: handles[0]});
  const right = () => sdk("previews.morphs.get", {preview: handles[1]});
  assert.deepEqual((await left()).values, {});
  assert.ok(Object.keys((await right()).values).length > 0);
  if ((await sdk("host.info")).capabilities.includes("previews.snapshot")) {
    report.camera = await cameras(sdk, handles);
    await click("front");
    passed("Both views can drive scale, pan and orientation without mismatched projections");
  }
  await capture("training");
  await click("feastPlan");
  await ready();
  assert.equal(await field("scenarioFood").inputValue(), "5");
  assert.match(await field("dailyCosts").textContent(), /3,48/);
  assert.match(await field("nutritionState").textContent(), /Избыток/);
  await capture("nutrition");
  await expand(frame, "files");
  const fed = await snapshot();
  assert.equal(fed.previewResult.day, 30);
  assert.equal(fed.previewResult.nutrition.reserve, 1);
  await click("swimPlan");
  await ready();
  const trained = await snapshot();
  assert.equal(trained.previewResult.nutrition.reserve, 0);
  assert.deepEqual(trained.previewResult.regions, fed.previewResult.regions);
  assert.notDeepEqual(trained.previewResult.morphs, fed.previewResult.morphs);

  await click("idlePlan");
  await ready();
  assert.match(await field("doseNote").textContent(), /Без тренировок/);
  assert.doesNotMatch(await frame.locator("body").innerText(), /5e-324/);
  const untrained = await snapshot();
  assert.equal(untrained.previewScenario.units, 0);
  assert.equal(untrained.previewResult.nutrition.reserve, 1);
  assert.ok(Object.values(untrained.previewResult.regions).every(r => r.condition <= 0));
  assert.notDeepEqual(untrained.previewResult.state, fed.previewResult.state);
  assert.deepEqual((await left()).values, {});
  assert.equal(await field("scenarioActivity").inputValue(), "");
  assert.equal(await field("scenarioUnits").isVisible(), false);
  await field("scenarioActivity").selectOption("swim");
  await ready();
  await field("scenarioUnits").fill("0");
  await ready();
  const previous = (await right()).values;
  assert.deepEqual((await snapshot()).previewResult.state, untrained.previewResult.state);
  await field("scenarioUnits").fill("-1");
  await ready(false);
  assert.match(await field("editorStatus").textContent(), /от 0 до 10000/);
  assert.deepEqual((await right()).values, previous);
  await field("scenarioUnits").fill("0");
  await ready();
  await field("scenarioActivity").selectOption("archery");
  await ready();
  assert.match(await field("scenarioUnitLabel").textContent(), /Событий/);
  await field("scenarioActivity").selectOption("swim");
  await ready();
  await field("scenarioUnits").fill("600");
  await ready();
  await field("scenarioActivity").selectOption("archery");
  await ready();
  assert.equal(await field("scenarioUnits").inputValue(), "10", "Do not turn 600 seconds into 600 hits");
  await field("daySlider").press("ArrowRight");
  await ready();
  assert.equal(await field("scenarioDays").inputValue(), "31");
  await field("daySlider").press("Home");
  await ready();
  assert.equal(await field("scenarioDays").inputValue(), "0");
  assert.deepEqual((await right()).values, {});
  await field("importFile").setInputFiles({name: "no-exercise.json", mimeType: "application/json",
    buffer: Buffer.from(JSON.stringify(untrained))});
  await idle();
  assert.deepEqual((await snapshot()).previewResult.state, untrained.previewResult.state);
  passed("Training, excess food and no workout are distinct, including zero days, invalid input and reimport");

  await field("live").uncheck();
  await click("swimPlan");
  await ready();
  assert.deepEqual((await right()).values, previous);
  assert.equal(await field("pairState").textContent(), "Не применено");
  await field("live").check();
  await idle();
  assert.notDeepEqual((await right()).values, previous);
  assert.equal(await field("pairState").textContent(), "Пара открыта");
  await field("trainingTab").press("ArrowRight");
  await idle();
  assert.equal(await field("sequenceTab").getAttribute("aria-selected"), "true");
  assert.equal(await field("emptyQueue").isVisible(), true);
  await click("sequenceWait");
  await click("sequenceAdd");
  await click("sequenceFood");
  const rows = frame.locator("#sequenceRows li");
  assert.equal(await rows.nth(0).locator("[data-wait-unit]").inputValue(), "1440");
  await rows.nth(1).locator("[data-action]").selectOption("activity/swim");
  await rows.nth(1).locator("[data-motion-unit]").selectOption("seconds");
  await rows.nth(1).locator("[data-quantity]").fill("600");
  await rows.nth(2).locator("[data-quantity]").fill("5");
  assert.equal(await field("sequenceFoodNote").isVisible(), true);
  await field("nutritionMode").selectOption("standalone");
  await ready();
  assert.equal(await field("sequenceFoodNote").isVisible(), false);
  await field("sequenceCycles").fill("30");
  await click("sequenceRun");
  await capture("queue");
  const repeated = await snapshot();
  assert.equal(repeated.interactionSequence.cycles, 30);
  assert.equal(repeated.interactionReplay.steps.length, 210);
  assert.equal(repeated.previewResult.day, 30);
  assert.deepEqual(repeated.previewResult.regions, fed.previewResult.regions);
  assert.equal(repeated.previewResult.nutrition.reserve, fed.previewResult.nutrition.reserve);
  await field("sequenceCycles").fill("300");
  await click("sequenceRun", true);
  assert.match(await field("sequenceStatus").textContent(), /2048/);
  assert.deepEqual((await snapshot()).previewResult.state, repeated.previewResult.state);
  await field("importFile").setInputFiles({name: "repeat.json", mimeType: "application/json",
    buffer: Buffer.from(JSON.stringify(repeated))});
  await idle();
  assert.equal(await field("sequenceCycles").inputValue(), "30");
  assert.deepEqual((await snapshot()).previewResult.state, repeated.previewResult.state);
  passed("Live toggle, keyboard navigation, waits, workload, meals, cycle limits and report restore");

  report.panelSizes = [await checkLayout()];
  const viewport = page.viewportSize();
  await page.setViewportSize({width: 1280, height: 900});
  await frame.waitForFunction(previous => document.documentElement.clientWidth < previous,
    report.panelSizes[0].width);
  report.panelSizes.push(await checkLayout());
  // Exercise widths below the host's current minimum in this disposable page.
  const style = await view.getAttribute("style");
  await view.evaluate(node => node.style.setProperty("width", "320px", "important"));
  // Chromium lays out the sandboxed frame asynchronously after its host is resized.
  await frame.waitForFunction(() => document.documentElement.clientWidth === 320);
  report.panelSizes.push(await checkLayout());
  assert.equal(report.panelSizes.at(-1).width, 320);
  for (const tab of ["manualTab", "trainingTab", "sequenceTab"]) {
    await click(tab);
    await checkLayout();
  }
  await view.evaluate((node, value) => value === null ? node.removeAttribute("style") : node.setAttribute("style", value), style);
  await page.setViewportSize(viewport);
  await frame.waitForFunction(original => document.documentElement.clientWidth === original,
    report.panelSizes[0].width);
  await click("sequenceClear");
  await click("trainingTab");
  await click("swimPlan");
  await ready();
  await click("close");
  assert.deepEqual(await sdk("morphs.get"), initial);
  assert.deepEqual((await sdk("previews.list")).previews, []);
  passed("All tabs fit the narrow panel and leave the main model intact");
};
