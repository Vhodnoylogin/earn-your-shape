/* Mount just the packaged editor and its scripts. No MorphBench server or game assets. */
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const assert = require("node:assert/strict");

async function editorPage(browser, built, errors) {
  // Follow the package's script order, including older flat preview builds.
  // The host SDK and application entry point belong to the real iframe suite.
  const html = fs.readFileSync(path.join(built, "index.html"), "utf8");
  const assets = [];
  for (const [, name] of html.matchAll(/<script\s+src="([\w/-]+\.js)"/g)) {
    if (name.startsWith("/") || name === "main.js") continue;
    assets.push(name);
    if (name === "editor.js") break;
  }
  assert.equal(assets.at(-1), "editor.js", "Missing editor entry point");
  const page = await browser.newPage();
  page.on("pageerror", error => errors.push(String(error)));
  const ids = [
    "activityHead",
    "activityMatrix",
    "morphHead",
    "morphMatrix",
    "rules",
    "globalRules",
    "nutritionRules",
    "rulesSummary",
    "editorStatus",
  ];
  await page.setContent(
    ids.map(id => '<div id="' + id + '"></div>').join("") +
      '<select id="maleProfile"></select><select id="femaleProfile"></select><select id="nutritionMode"><option>off</option><option>standalone</option><option>survival</option><option>auto</option></select>'
  );
  for (const name of assets) await page.addScriptTag({ path: path.join(built, name) });
  return { page, assets };
}
module.exports = { editorPage };
