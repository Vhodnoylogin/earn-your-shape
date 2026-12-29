/* Compare trusted unpacked packages in separate pages of the same headless Chromium. */
"use strict";
const path = require("node:path");
const assert = require("node:assert/strict");
const { createHash } = require("node:crypto");
const playwright = require(process.env.LP_PLAYWRIGHT || "playwright");
const { editorPage } = require("./editor-page.cjs");
const digest = text => createHash("sha256").update(text).digest("hex");
const median = values => values.slice().sort((a, b) => a - b)[Math.floor(values.length / 2)];

async function prepare(page) {
  await page.evaluate(async () => {
    const { Kernel, Simulation } = LivingPhysiqueWorkbench;
    const kernel = await Kernel.create(LivingPhysiqueModule);
    let calls = 0;
    const transport = {
      request(value) {
        calls++;
        return kernel.request(value);
      },
    };
    const config = { settings: LivingPhysiqueCatalog.settings, profiles: LivingPhysiqueCatalog.profiles };
    const sim = new Simulation(transport, config, "himbo");
    for (let day = 1; day <= 30; day++) sim.act("activity", { day, activity: "swim", units: 600 });
    const editor = new LivingPhysiqueEditor.ConfigEditor({ simulation: () => sim });
    const descriptor = sim.describe();
    const labels = Object.fromEntries(descriptor.regionOrder.map(key => [key, key]));
    editor.mount(sim, descriptor, labels, {}, {});
    // Draft edits remain separate from the unchanged session being extended.
    document.querySelector('[data-setting^="morph."][data-setting$=".above.arms"]').value = "0.51";
    window.measureEditor = () => {
      let draft;
      const start = performance.now();
      for (let i = 0; i < 22; i++) draft = editor.draft();
      const draftMs = (performance.now() - start) / 22;
      calls = 0;
      const appendStart = performance.now();
      const next = sim.forAppend ? sim.forAppend() : sim.reconfigured(sim.config);
      next.act("activity", { day: 31, activity: "swim", units: 600 });
      const appendMs = performance.now() - appendStart;
      return {
        draft: JSON.stringify(draft),
        report: JSON.stringify(next.snapshot("comparison")),
        draftMs,
        appendMs,
        calls,
      };
    };
  });
}

async function compare() {
  const inputs = process.argv.slice(2).map(folder => path.resolve(folder));
  assert.equal(inputs.length, 2, "Usage: compare-editor.cjs <reference-folder> <candidate-folder>");
  const browser = await playwright.chromium.launch({ executablePath: process.env.LP_CHROME, headless: true });
  try {
    const errors = [],
      pages = [],
      series = [[], []];
    for (const built of inputs) {
      const { page } = await editorPage(browser, built, errors);
      await prepare(page);
      pages.push(page);
    }
    let expected;
    for (let round = 0; round < 13; round++) {
      for (const index of round % 2 ? [1, 0] : [0, 1]) {
        const { draft, report, ...sample } = await pages[index].evaluate(() => window.measureEditor());
        const hashes = { draft: digest(draft), report: digest(report) };
        expected ??= hashes;
        assert.deepEqual(hashes, expected, "The edited profile or day 31 simulation changed");
        if (round >= 2) series[index].push(sample);
      }
    }
    assert.deepEqual(errors, []);
    const summary = series.map(rows =>
      Object.fromEntries(
        ["draftMs", "appendMs", "calls"].map(field => [field, median(rows.map(row => row[field]))])
      )
    );
    console.log(
      JSON.stringify(
        {
          browser: browser.version(),
          pairs: series[0].length,
          hashes: expected,
          reference: summary[0],
          candidate: summary[1],
        },
        null,
        2
      )
    );
  } finally {
    await browser.close();
  }
}
compare().catch(error => {
  console.error(error.stack);
  process.exitCode = 1;
});
