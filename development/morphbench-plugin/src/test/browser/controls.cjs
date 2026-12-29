/* Shared controls for acceptance tests of the actual two-tab add-on. */
"use strict";
const assert = require("node:assert/strict");
const {expand} = require("./paths.cjs");

function controls(frame) {
  const field = id => frame.locator("#" + id);
  const rows = field("sequenceRows").locator("li");
  const sdk = (method, params = {}) => frame.evaluate(({method, params}) =>
    MorphbenchAddon.request(method, params), {method, params});
  async function idle(error = false) {
    await frame.waitForFunction(() => !document.body.hasAttribute("aria-busy"));
    const status = field("status");
    const text = await status.textContent();
    assert.equal(await status.evaluate(node => node.classList.contains("error")), error, text);
    return text;
  }
  async function ready(valid = true) {
    await frame.waitForFunction(valid => {
      const node = document.querySelector("#editorStatus");
      return node.dataset.pending === "false" && node.dataset.valid === String(valid);
    }, valid);
    const notice = await field("editorStatus").textContent();
    assert.equal(await field("exportMatrix").isDisabled(), !valid, notice);
    return notice;
  }
  async function click(id, error = false) {
    await field(id).click();
    return idle(error);
  }
  async function tab(id) {
    await field(id + "Tab").click();
    assert.equal(await field(id + "Tab").getAttribute("aria-selected"), "true");
    assert.ok(await field(id).isVisible());
  }
  async function add(action, quantity) {
    await field("sequenceAdd").click();
    const row = rows.last();
    await row.locator("[data-action]").selectOption(action);
    await row.locator("[data-quantity]").fill(String(quantity));
    return row;
  }
  async function list(steps, cycles = 1) {
    await tab("simulation");
    if (await rows.count()) await field("sequenceClear").click();
    for (const [action, quantity] of steps) await add(action, quantity);
    await field("sequenceCycles").fill(String(cycles));
  }
  async function simulate({error = false, skip = true} = {}) {
    await field("sequenceRun").click();
    if (skip && !error) {
      await frame.waitForFunction(() => !document.getElementById("finish").hidden &&
        !document.getElementById("running").hidden || !document.body.hasAttribute("aria-busy"));
      if (await field("finish").isVisible()) await field("finish").click();
    }
    const text = await idle(error);
    if (!error) assert.match(text, /Симуляция завершена/);
    return text;
  }
  async function importFile(data, error = false) {
    await tab("matrix");
    await expand(frame, "files");
    await field("importFile").setInputFiles(typeof data === "string" ? data : {
      name: "roundtrip.json", mimeType: "application/json", buffer: Buffer.from(JSON.stringify(data), "utf8")
    });
    return idle(error);
  }
  async function snapshot() {
    await tab("simulation");
    await expand(frame, "results");
    await click("export");
    return JSON.parse(await field("report").inputValue());
  }
  async function geometry() {
    await tab("simulation");
    await expand(frame, "results", "details");
    await click("geometry");
    assert.match(await field("measurement").textContent(), /Изменено вершин \d+ \/ [1-9]\d*\. Максимальное смещение \d+\.\d+/);
  }
  async function mode(name) {
    await field("nutritionMode").selectOption(name);
    await ready();
  }
  async function select(id, value) {
    await field(id).selectOption(value);
    await idle();
  }
  return {field, rows, sdk, idle, ready, click, tab, add, list, simulate, importFile, snapshot, geometry, mode, select};
}

module.exports = controls;
