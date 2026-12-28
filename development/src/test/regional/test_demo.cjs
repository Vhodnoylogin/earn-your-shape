// Run on the generated, local training page. Uses no browser, network or game data.
"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const page = fs.readFileSync(process.argv[2], "utf8");
assert.doesNotMatch(page, /(?:src|href)=|LP_DATA|<script\s/i);
const [script] = page.matchAll(/<script>([\s\S]+?)<\/script>/g);
assert.ok(script);
function node() {
  return {
    handlers: {}, attrs: {}, innerHTML: "", textContent: "",
    addEventListener(event, fn) { this.handlers[event] = fn; },
    setAttribute(name, text) { this.attrs[name] = text; }
  };
}
const ids = Object.fromEntries(Array.from(page.matchAll(/\sid="(\w+)"/g), m => [m[1], node()]));
const buttons = Array.from(page.matchAll(/<button data-day="(\d+)"/g),
  m => Object.assign(node(), {dataset: {day: m[1]}}));
ids.day.value = "14";
ids.family.value = "himbo";
const document = {
  getElementById(id) { assert.ok(ids[id], id); return ids[id]; },
  querySelectorAll(selector) { assert.equal(selector, "[data-day]"); return buttons; }
};
vm.runInNewContext(script[1], {document}, {timeout: 1000});
assert.match(ids.left.innerHTML, /Бицепсы.*\+0,4313/);
assert.match(ids.right.innerHTML, /Бицепсы.*\+0,1068/);
assert.deepEqual(buttons.map(b => b.dataset.day), ["0", "7", "14", "21", "42"]);
let count = 0;
for (const family of ["himbo", "cbbe", "3ba"]) {
  ids.family.value = family;
  ids.family.handlers.change();
  for (const key of ["upper", "lower"]) {
    ids[key].handlers.click();
    const upper = key === "upper";
    assert.equal(ids[key].attrs["aria-pressed"], "true");
    for (let day = 0; day <= 42; ++day) {
      ids.day.value = String(day);
      ids.day.handlers.input();
      assert.equal(ids.date.textContent, "День " + day);
      assert.ok(ids.period.textContent.includes(!day ? "До" : day <= 21 ? "тренировок" : "Отдых"));
      assert.equal((ids.plot.innerHTML.match(/<polyline/g) || []).length, 2);
      assert.equal((ids.values.innerHTML.match(/<td>/g) || []).length, upper ? 6 : 4);
      assert.ok(ids.values.innerHTML.includes(family === "himbo" ?
        (upper ? "ArmsBiceps" : "LegsCalfSize") : (upper ? "MuscleArms" : "CalfSize")));
      assert.doesNotMatch(JSON.stringify(ids), /NaN|Infinity|undefined|null/);
      ++count;
    }
    for (const b of buttons) {
      b.handlers.click();
      assert.equal(ids.date.textContent, "День " + b.dataset.day);
      assert.deepEqual(buttons.filter(x => x.attrs["aria-current"] === "true"), [b]);
    }
  }
}
console.log("Training view OK. " + count + " displayed states, all day shortcuts.");
