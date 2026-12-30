/* Drive the installed editor on the zero builds from the BodySlide tests.
 * Run on a private MorphBench host. No packages, models or reports are written.
 */
"use strict";
const assert = require("node:assert/strict");
const {execFileSync} = require("node:child_process");
const path = require("node:path");
const playwright = require(process.env.LP_PLAYWRIGHT || "playwright");
const controls = require("./controls.cjs");

const [url, native, standard, regional] = process.argv.slice(2);
assert.ok(url && native && standard && regional, "Use URL, native CLI, standard and regional profile roots");
assert.match(url, /^http:\/\/127\.0\.0\.1:\d+$/);
const roots = {standard, regional};

function endpoint(config, profile) {
  function call(op, day, state) {
    const request = {schema: 1, op, day, state, config, profile};
    const data = execFileSync(native, [], {
      input: JSON.stringify(request) + "\n", encoding: "utf8", timeout: 30000, windowsHide: true
    });
    const reply = JSON.parse(data);
    assert.ok(reply.ok, reply.error);
    return reply;
  }
  return call("advance", 1200, call("initial", 0).state).morphs;
}

async function check(ui, weight, family, training, variant) {
  const folder = (variant ? "variant" : "original") + "-zero-" + family;
  const stem = family === "himbo" ? "malebody" : "femalebody";
  const model = folder + "/meshes/actors/character/character assets/" + stem + "_" + weight + ".nif";
  await ui.select("profile", family);
  await ui.select("trainingMode", training);
  await ui.select("model", model);
  if (variant) {
    await ui.importFile(path.join(roots[training], family, "SKSE/Plugins/LivingPhysique/profiles", family + ".json"));
    await ui.ready();
    await ui.tab("simulation");
  }
  await ui.mode("standalone");
  await ui.list([["wait/days", 1200]]);
  await ui.click("open");
  const {previews} = await ui.sdk("previews.list");
  assert.equal(previews.length, 2);
  await ui.simulate();
  await ui.geometry();
  const {geometry, result, config} = await ui.snapshot();
  assert.equal(geometry.resource, model);
  assert.ok(geometry.shapes.some(shape => shape.changed > 0));
  assert.equal(result.profile, family);
  assert.equal(result.day, 1200);
  assert.equal(result.nutrition.reserve, -1);
  const regions = Object.values(result.regions);
  assert.equal(regions.length, training === "standard" ? 6 : 12);
  assert.ok(regions.every(region => region.condition === -1));
  const expected = endpoint(config, family);
  assert.deepEqual(result.morphs, expected);
  const extra = Object.keys(expected).filter(name => name.startsWith("EYS_"));
  assert.equal(extra.length, variant ? 10 : 0);
  assert.equal(extra.filter(name => expected[name] !== 0).length, variant ? 8 : 0);
  const [left, right] = await Promise.all(previews.map(({preview}) => ui.sdk("previews.morphs.get", {preview})));
  assert.ok(Object.values(left.values).every(value => value === 0));
  for (const name of Object.keys(expected)) assert.ok(right.names.includes(name), "Missing TRI control " + name);
  for (const name of new Set([...Object.keys(expected), ...Object.keys(right.values)])) {
    assert.equal(right.values[name] ?? 0, expected[name] ?? 0, name);
  }
  await ui.click("close");
  assert.equal((await ui.sdk("previews.list")).previews.length, 0);
  console.log(folder, "weight", weight * 100, training, "passed");
}

async function run() {
  const browser = await playwright.chromium.launch({
    executablePath: process.env.LP_CHROME, headless: true, args: ["--enable-unsafe-swiftshader"]
  });
  try {
    for (const weight of [0, 1]) {
      const page = await browser.newPage({viewport: {width: 1920, height: 1080}});
      const errors = [];
      page.on("pageerror", error => errors.push(error.message));
      await page.route("**/*", route => new URL(route.request().url()).origin === url ?
        route.continue() : route.abort());
      await page.goto(url, {waitUntil: "domcontentloaded"});
      await page.locator("#addon-tab-living-physique").click();
      const iframe = page.locator("iframe.addon-frame");
      await iframe.waitFor({state: "visible"});
      const frame = await (await iframe.elementHandle()).contentFrame();
      await frame.waitForFunction(() => document.getElementById("status")?.textContent.includes("WebAssembly готово"));
      const ui = controls(frame);
      await ui.tab("simulation");
      // Finish all stock checks before replacing any profiles in the editor.
      for (const variant of [false, true]) {
        for (const family of ["himbo", "cbbe", "3ba"]) {
          for (const training of Object.keys(roots)) await check(ui, weight, family, training, variant);
        }
      }
      assert.deepEqual(errors, []);
      await page.close();
    }
  } finally {
    await browser.close();
  }
}
run().catch(error => { console.error(error); process.exitCode = 1; });
