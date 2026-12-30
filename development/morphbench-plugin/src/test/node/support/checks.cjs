"use strict";
const assert = require("node:assert/strict");
const copy = value => JSON.parse(JSON.stringify(value));
const tolerance = 2e-12;
const report = {
  schema: 1,
  kind: "living-physique-offline-tests",
  environment: "Node.js detached SDK mock; no browser, renderer or game execution",
  started: new Date().toISOString(),
  node: process.version,
  numericTolerance: { absolute: tolerance, relative: tolerance },
  cases: [],
  assertions: 0,
  nativeRequests: 0,
  wasmRequests: 0,
  maximumNumericDifference: 0,
};
function check(condition, message) {
  ++report.assertions;
  assert.ok(condition, message);
}
function equal(a, b, message) {
  ++report.assertions;
  assert.deepEqual(a, b, message);
}
async function rejected(operation, message) {
  ++report.assertions;
  await assert.rejects(operation, message);
}
async function test(name, operation) {
  const began = Date.now();
  try {
    await operation();
    report.cases.push({ name, passed: true, milliseconds: Date.now() - began });
  } catch (error) {
    report.cases.push({ name, passed: false, error: error.stack, milliseconds: Date.now() - began });
    throw error;
  }
}
function numericCompare(native, wasm, where = "response") {
  if (typeof native === "number") {
    check(typeof wasm === "number" && Number.isFinite(wasm), where + " is finite numeric");
    const difference = Math.abs(native - wasm);
    report.maximumNumericDifference = Math.max(report.maximumNumericDifference, difference);
    check(
      difference <= tolerance * Math.max(1, Math.abs(native), Math.abs(wasm)),
      where + " within numeric tolerance"
    );
  } else if (Array.isArray(native)) {
    equal(native.length, wasm.length, where + " array length");
    native.forEach((value, index) => numericCompare(value, wasm[index], where + "[" + index + "]"));
  } else if (native && typeof native === "object") {
    equal(
      Object.keys(native)
        .filter(key => key !== "state")
        .sort(),
      Object.keys(wasm)
        .filter(key => key !== "state")
        .sort(),
      where + " fields"
    );
    for (const key of Object.keys(native))
      if (key !== "state") numericCompare(native[key], wasm[key], where + "." + key);
  } else equal(native, wasm, where);
}

module.exports = { report, copy, tolerance, check, equal, rejected, test, numericCompare };
