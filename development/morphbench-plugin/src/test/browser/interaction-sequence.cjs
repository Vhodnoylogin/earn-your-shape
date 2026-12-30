/* Browser acceptance of the installed add-on on a private Morphbench host. */
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const path = require("node:path");
const {createHash} = require("node:crypto");

function options(args) {
  const result = {};
  for (let i = 0; i < args.length; i += 2) {
    assert.ok(args[i].startsWith("--") && args[i + 1], "Use --name value pairs");
    result[args[i].slice(2)] = args[i + 1];
  }
  for (const name of ["url", "output", "zip"]) assert.ok(result[name], `Required --${name}`);
  result.url = result.url.replace(/\/$/, "");
  assert.match(result.url, /^http:\/\/127\.0\.0\.1:\d+$/, "Use an explicit private loopback host");
  result.output = path.resolve(result.output);
  require("./paths.cjs").checkEvidence(result.output);
  return result;
}

const args = options(process.argv.slice(2));
const playwright = require(args.playwright || process.env.LP_PLAYWRIGHT || "playwright");
const report = {schema: 1, kind: "living-physique-interaction-sequence-ui", url: args.url, cases: [], pageErrors: [], requestErrors: []};
const passed = name => report.cases.push({name, passed: true});

async function test() {
  await fs.mkdir(args.output, {recursive: true});
  const archive = await fs.readFile(args.zip);
  report.archiveSha256 = createHash("sha256").update(archive).digest("hex");
  const build = JSON.parse(await fs.readFile(path.join(path.dirname(args.zip), "build-report.json"), "utf8"));
  assert.equal(report.archiveSha256, build.archiveSha256);
  const installed = await (await fetch(args.url + "/api/addons")).json();
  report.installed = installed.addons.find(addon => addon.id === "living-physique");
  assert.ok(report.installed?.enabled && report.installed.compatible);
  assert.equal(report.installed.version, args.version || require("./paths.cjs").version);

  const context = await playwright.chromium.launchPersistentContext(path.join(args.output, "browser-profile"), {
    executablePath: args.chrome || process.env.LP_CHROME,
    headless: true, viewport: {width: 1920, height: 1200}, args: ["--enable-unsafe-swiftshader"]
  });
  try {
    const page = context.pages()[0] || await context.newPage();
    report.browser = context.browser()?.version();
    page.on("pageerror", error => report.pageErrors.push(error.stack || error.message));
    page.on("requestfailed", request => {
      report.requestErrors.push({url: request.url(), failure: request.failure()?.errorText});
    });
    page.on("response", response => {
      if (response.status() >= 400) report.requestErrors.push({url: response.url(), status: response.status()});
    });
    await page.goto(args.url + "/", {waitUntil: "domcontentloaded"});
    await page.locator("#addon-tab-living-physique").click();
    const frame = await (await page.locator("iframe.addon-frame").elementHandle()).contentFrame();
    const waitOptions = {timeout: 30000};
    await frame.waitForFunction(() => document.querySelector("#status").textContent.includes("WebAssembly готово"), null, waitOptions);
    assert.deepEqual(await frame.evaluate(() => LivingPhysiqueCatalog.source), build.source);
    const ui = require("./controls.cjs")(frame);
    const {sdk, click, idle, snapshot, rows, list, simulate, mode, geometry, importFile, ready} = ui;
    const previews = async () => (await sdk("previews.list")).previews;
    const readback = preview => sdk("previews.morphs.get", {preview});
    const activeValues = values => Object.fromEntries(Object.entries(values).filter(([, amount]) => amount !== 0));
    const mainBefore = await sdk("morphs.get");
    assert.deepEqual(await previews(), []);
    await require("./studio.cjs")({args, page, frame, click, idle, snapshot, sdk, passed, report});
    await mode("standalone");
    await frame.locator("#model").selectOption(args.model || require("./paths.cjs").models(args.models).himbo);
    await idle();
    await click("open");
    const [left, right] = (await previews()).map(item => item.preview);
    assert.ok(left && right, "Two SDK-owned previews opened");
    await list([["activity/swim", 300], ["activity/melee", 120], ["food", 4], ["wait/minutes", 30]]);
    assert.deepEqual(await rows.locator(".unit").allTextContents(), ["с", "раз", "шт.", "игр. мин"]);
    await simulate();
    const sample = await snapshot();
    assert.equal(sample.previewMode, "sequence");
    assert.equal(sample.result.day, 30 / 1440);
    assert.deepEqual(sample.interactionSequence.steps, [
      {kind: "activity", activity: "swim", quantity: 300, unit: "seconds"},
      {kind: "activity", activity: "melee", quantity: 120, unit: "events"},
      {kind: "food", quantity: 4}, {kind: "wait", quantity: 30}
    ]);
    const survival = sample.interactionSequence.survival;
    assert.deepEqual(sample.interactionReplay, {
      origin: {op: "initial", day: 0, survival},
      steps: [
        {op: "activity", day: 0, survival, activity: "swim", units: 300},
        {op: "activity", day: 0, survival, activity: "melee", units: 120},
        ...Array.from({length: 4}, () => ({op: "feed", day: 0, survival, portions: 1})),
        {op: "advance", day: 30 / 1440, survival}
      ]
    });
    assert.equal(sample.previewResult.day, 30 / 1440);
    assert.ok(sample.previewResult.nutrition.reserve > 0);
    assert.ok(Object.values(sample.previewResult.regions).every(region => region.condition > 0));
    assert.equal(await frame.locator("#timeline li").count(), 8);
    assert.deepEqual(activeValues((await readback(right)).values), activeValues(sample.previewResult.morphs));
    assert.deepEqual(activeValues((await readback(left)).values), {});
    await geometry();
    const measured = await snapshot();
    assert.ok(measured.geometry.shapes.some(shape => shape.changed > 0));
    await fs.writeFile(path.join(args.output, "example-report.json"), JSON.stringify(measured, null, 2) + "\n");
    passed("Mixed sequence applied to just one of two previews with measured vertex changes");
    await simulate();
    assert.deepEqual((await snapshot()).previewResult.state, sample.previewResult.state);
    await rows.nth(2).locator("[data-quantity]").fill("1.5");
    await simulate({error: true});
    assert.deepEqual((await snapshot()).previewResult.state, sample.previewResult.state);
    await rows.nth(2).locator("[data-quantity]").fill("4");
    await rows.nth(3).locator("[data-quantity]").fill("4320");
    await simulate();
    const restAfter = await snapshot();
    const moveUp = rows.nth(3).getByRole("button", {name: "Переместить выше"});
    await moveUp.click();
    await rows.nth(2).getByRole("button", {name: "Переместить выше"}).click();
    await rows.nth(1).getByRole("button", {name: "Переместить выше"}).click();
    await simulate();
    const restBefore = await snapshot();
    assert.equal(restAfter.previewResult.day, restBefore.previewResult.day);
    assert.notDeepEqual(restAfter.previewResult.state, restBefore.previewResult.state);
    assert.equal(restBefore.interactionSequence.steps[0].kind, "wait");
    passed("Replay starts from neutral, rejects invalid food atomically and keeps action order significant");

    await importFile(sample);
    assert.equal(await rows.count(), 4);
    const imported = await snapshot();
    assert.deepEqual(imported.interactionSequence, sample.interactionSequence);
    assert.deepEqual(imported.interactionReplay, sample.interactionReplay);
    assert.deepEqual(imported.previewResult.state, sample.previewResult.state);
    await ui.tab("matrix");
    await require("./paths.cjs").expand(frame, "rulePanel");
    await frame.locator('[data-setting="rules.gain.arms"]').fill("0.3");
    await ready();
    const edited = await snapshot();
    assert.deepEqual(edited.interactionSequence, sample.interactionSequence);
    assert.deepEqual(edited.interactionReplay, sample.interactionReplay);
    assert.ok(edited.previewResult.regions.arms.condition > sample.previewResult.regions.arms.condition);
    assert.equal(edited.previewResult.day, sample.previewResult.day);
    passed("Report import and matrix editing replay the same interaction sequence");

    await click("close");
    assert.deepEqual(await previews(), []);
    assert.deepEqual(await sdk("morphs.get"), mainBefore);
    assert.deepEqual(report.pageErrors, []);
    assert.deepEqual(report.requestErrors, []);
    passed("Preview cleanup preserves the host main morphs");
  } finally {
    await context.close();
  }
}

test().then(() => { report.passed = true; }).catch(error => {
  report.passed = false;
  report.error = error.stack || String(error);
  process.exitCode = 1;
}).finally(async () => {
  await fs.writeFile(path.join(args.output, "verification.json"), JSON.stringify(report, null, 2) + "\n");
  console.log(JSON.stringify({passed: report.passed, cases: report.cases.length, error: report.error}));
});
