'use strict';
const path = require('node:path');
const {version} = require('../../main/web/addon.json');
const archive = 'target/LivingPhysique-Morphbench-' + version + '.zip';

function checkEvidence(output) {
  const root = path.resolve(process.env.LP_EVIDENCE_ROOT || path.join(__dirname, '../../../target/evidence'));
  const rel = path.relative(root, output);
  if (!rel || rel === '..' || rel.startsWith('..' + path.sep) || path.isAbsolute(rel)) {
    throw new Error('Use a subdirectory of LP_EVIDENCE_ROOT or target/evidence');
  }
}
// The legacy suites exercise the calibration and manual clocks. The studio
// suite deliberately starts on the default training tab instead.
async function workspace(frame, tab = "manual") {
  await frame.locator("#" + tab + "Tab").click();
  await frame.waitForFunction(tab => !document.querySelector("#open").disabled &&
    document.getElementById(tab + "Tab").getAttribute("aria-selected") === "true", tab);
  await frame.evaluate(() => {
    for (const id of ["parameters", "bodyResults", "history"]) document.getElementById(id).open = true;
  });
}
module.exports = {version, archive, checkEvidence, workspace};
