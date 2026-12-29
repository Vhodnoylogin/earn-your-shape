'use strict';
const fs = require('node:fs');
const assert = require('node:assert/strict');
const path = require('node:path');
const {version} = require('../../main/web/addon.json');
const archive = 'target/EarnYourShape-MorphBench-' + version + '.zip';

function checkEvidence(output) {
  const root = path.resolve(process.env.LP_EVIDENCE_ROOT || path.join(__dirname, '../../../target/evidence'));
  const rel = path.relative(root, output);
  if (!rel || rel === '..' || rel.startsWith('..' + path.sep) || path.isAbsolute(rel)) {
    throw new Error('Use a subdirectory of LP_EVIDENCE_ROOT or target/evidence');
  }
}
const defaults = Object.freeze({
  himbo: 'HIMBO-5.8/malebody_1.nif',
  cbbe: 'CBBE-2.0.3/femalebody_1.nif',
  '3ba': '3BA-2.48/femalebody_1.nif',
  bhunp: 'BHUNP-3.34-NeverNude/femalebody_1.nif'
});

function models(file) {
  if (!file) return defaults;
  const catalog = JSON.parse(fs.readFileSync(file, 'utf8').replace(/^\uFEFF/, ''));
  assert.deepEqual(Object.keys(catalog).sort(), Object.keys(defaults).sort(), 'One NIF per profile is required');
  for (const [name, nif] of Object.entries(catalog)) {
    assert.ok(typeof nif === 'string' && /\.nif$/i.test(nif), 'Missing NIF for ' + name);
    assert.ok(!path.win32.isAbsolute(nif) && !nif.split(/[\\/]/).includes('..'), 'Use a catalog-relative NIF');
  }
  return Object.freeze(catalog);
}

async function expand(frame, ...sections) {
  for (const id of sections) {
    const panel = frame.locator("#" + id);
    if (!await panel.evaluate(node => node.open)) await panel.locator(":scope > summary").click();
  }
}

module.exports = {version, archive, checkEvidence, models, expand};
