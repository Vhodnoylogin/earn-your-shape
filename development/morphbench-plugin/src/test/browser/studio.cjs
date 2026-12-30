/* Scenario tabs on the actual installed, sandboxed MorphBench add-on. */
"use strict";
const path = require("node:path");
const assert = require("node:assert/strict");
const {models} = require("./paths.cjs");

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
  const ui = require("./controls.cjs")(frame);
  const {field, list, add, rows, mode, simulate, importFile} = ui;
  const view = page.locator("iframe.addon-frame");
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
    await frame.evaluate(() => {
      for (const el of document.querySelectorAll(".scroll")) el.scrollTo(0, 0);
    });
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
  const expected = models(args.models);
  assert.deepEqual(await frame.getByRole("tab").allTextContents(), ["Симуляция", "Матрица"]);
  assert.equal(await field("simulationTab").getAttribute("aria-selected"), "true");
  assert.equal(await field("model").inputValue(), args.model || expected.himbo);
  assert.equal(await rows.count(), 2);
  assert.equal(await rows.locator("select").count(), 2);
  assert.equal(await rows.locator("input").count(), 2);
  assert.ok(await field("sequenceAdd").evaluate(n => n.offsetTop >= document.getElementById("sequenceRows").offsetTop));
  assert.ok(await field("sequenceRun").isVisible());
  assert.equal(await field("exportMatrix").isVisible(), false);
  assert.equal(await field("results").isVisible(), false);
  await mode("off");
  // The first start loads both models even without pressing "Open pair".
  await simulate();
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
  await field("resultTitle").click();
  await capture("simulation");
  await field("simulationTab").press("ArrowRight");
  assert.ok(await field("matrix").isVisible());
  assert.ok(await field("exportMatrix").isVisible());
  assert.equal(await field("sequenceRun").isVisible(), false);
  await capture("matrix");
  await field("matrixTab").press("ArrowLeft");
  assert.ok(await field("simulation").isVisible());
  const trained = await require("./playback.cjs")(frame, ui, handles, report, page);
  passed("One, sixty and 2048 operations each play over eight seconds. Only the right side changes. Stop rolls back both the result and the mesh");
  const training = [["wait/days", 1], ["activity/swim", 600]];
  await list(training, 30);
  await add("food", 5);
  assert.ok(await field("sequenceFoodNote").isVisible());
  await mode("standalone");
  assert.equal(await field("sequenceFoodNote").isVisible(), false);
  await simulate();
  const fed = await snapshot();
  assert.equal(fed.result.day, 30);
  assert.equal(fed.interactionReplay.steps.length, 210);
  assert.equal(fed.result.nutrition.reserve, 1);
  assert.equal(trained.result.nutrition.reserve, 0);
  assert.deepEqual(trained.result.regions, fed.result.regions);
  assert.notDeepEqual(trained.result.morphs, fed.result.morphs);
  await field("sequenceCycles").fill("300");
  await simulate({error: true});
  assert.match(await field("sequenceStatus").textContent(), /2048/);
  assert.ok(await rows.nth(2).evaluate(node => node.getAttribute("aria-invalid") === "true"));
  assert.deepEqual((await snapshot()).state, fed.state);
  await importFile(fed);
  assert.equal(await field("sequenceCycles").inputValue(), "30");
  assert.deepEqual((await snapshot()).state, fed.state);
  await rows.nth(1).getByRole("button", {name: "Удалить действие"}).click();
  await simulate();
  const untrained = await snapshot();
  assert.equal(untrained.result.nutrition.reserve, 1);
  assert.ok(Object.values(untrained.result.regions).every(r => r.condition <= 0));
  assert.notDeepEqual(untrained.state, fed.state);
  assert.deepEqual((await left()).values, {});
  const previous = (await right()).values;
  await add("activity/swim", -1);
  await simulate({error: true});
  assert.deepEqual((await right()).values, previous);
  await rows.last().locator("[data-quantity]").fill("600");
  await rows.last().locator("[data-action]").selectOption("activity/archery");
  assert.equal(await rows.last().locator("[data-quantity]").inputValue(), "10");
  await importFile(untrained);
  assert.deepEqual((await snapshot()).state, untrained.state);
  passed("Training, meals, inactivity, cycle limits, event units, invalid input and reimport");
  await field("sequenceClear").click();
  assert.ok(await field("emptyQueue").isVisible());
  assert.ok(await field("sequenceRun").isDisabled());
  assert.equal(await field("sequenceCycles").inputValue(), "1");
  await list(training, 30);
  await mode("off");
  if ((await sdk("host.info")).capabilities.includes("exports.cancel")) await sdk("exports.cancel");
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
  for (const tab of ["matrixTab", "simulationTab"]) {
    await click(tab);
    await checkLayout();
  }
  await view.evaluate((node, value) => value === null ? node.removeAttribute("style") : node.setAttribute("style", value), style);
  await page.setViewportSize(viewport);
  await frame.waitForFunction(original => document.documentElement.clientWidth === original,
    report.panelSizes[0].width);
  await click("sequenceClear");

  await click("close");
  assert.deepEqual(await sdk("morphs.get"), initial);
  assert.deepEqual((await sdk("previews.list")).previews, []);
  passed("All tabs fit the narrow panel and leave the main model intact");
};
