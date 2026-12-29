/* Shared native/WASM arithmetic and detached SDK lifecycle checks. No browser/game claim. */
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
const Native = require("./support/native.cjs");
const { report, check, test, equal, numericCompare } = require("./support/checks.cjs");

const root = path.resolve(__dirname, "../../..");
const plugin = path.resolve(process.argv[2] || path.join(root, "target/plugin"));
const cli = process.argv[3] && path.resolve(process.argv[3]);
const previewsOnly = process.argv[2] === "--previews-only";
if (!cli && !previewsOnly)
  throw new Error("Pass --previews-only or <built-plugin-folder> <native-workbench-cli.exe> [report.json]");
const sha = filename => crypto.createHash("sha256").update(fs.readFileSync(filename)).digest("hex");

async function previewTests(PreviewPair) {
  await require("./preview/writes.cjs")(PreviewPair);
  await require("./preview/lifecycle.cjs")(PreviewPair);
}

async function main() {
  if (previewsOnly) {
    await previewTests(require(path.join(root, "src/main/web/workbench.js")).PreviewPair);
    report.passed = true;
    return;
  }
  const kernelPath = path.join(plugin, "kernel.js"),
    sourcePath = path.join(plugin, "source.json");
  report.inputs = {
    plugin,
    cli,
    nativeCliSha256: sha(cli),
    kernelAssetSha256: sha(kernelPath),
    sourceLockSha256: sha(sourcePath),
    source: JSON.parse(fs.readFileSync(sourcePath, "utf8")),
  };
  require(path.join(plugin, "catalog.js"));
  const catalog = globalThis.LivingPhysiqueCatalog,
    config = { settings: catalog.settings, profiles: catalog.profiles };
  // Older packages load their framing helper separately.
  if (fs.existsSync(path.join(plugin, "preview-framing.js"))) require(path.join(plugin, "preview-framing.js"));
  const { Kernel, Simulation, PreviewPair } = require(path.join(plugin, "workbench.js"));
  const sequence = require(path.join(plugin, "sequence.js"));
  const factory = require(kernelPath);
  // Record the exact compiled bytes consumed by the real synchronous constructor.
  // Emscripten SINGLE_FILE can use an escaped binary string rather than base64.
  const originalModule = WebAssembly.Module;
  let kernel;
  WebAssembly.Module = new Proxy(originalModule, {
    construct(target, args) {
      report.inputs.embeddedWasmSha256 = crypto.createHash("sha256").update(Buffer.from(args[0])).digest("hex");
      report.inputs.embeddedWasmBytes = args[0].byteLength;
      return Reflect.construct(target, args, target);
    },
  });
  try {
    kernel = await Kernel.create(factory);
  } finally {
    WebAssembly.Module = originalModule;
  }
  check(typeof report.inputs.embeddedWasmSha256 === "string", "Actual WASM constructor input was recorded");
  const native = new Native(cli);
  const base = (profile, op, extra = {}) => ({ schema: 1, op, config, profile, ...extra });
  const wasm = request => {
    ++report.wasmRequests;
    return kernel.request(request);
  };
  const both = async request => {
    const n = await native.request(request),
      w = wasm(request);
    check(n.ok, "Native operation accepted");
    numericCompare(n, w);
    return { n, w };
  };
  const invalid = async request => {
    const n = await native.request(request);
    check(!n.ok && typeof n.error === "string", "Native rejects invalid request");
    ++report.wasmRequests;
    ++report.assertions;
    assert.throws(() => kernel.request(request), "WASM rejects invalid request");
  };
  try {
    const runtime = { Simulation, config, sequence, kernel, native, base, wasm, both, invalid };
    await require("./studio.cjs")({ plugin, kernel, config, test, both, check, equal });
    await require("./workbench/model.cjs")(runtime);
    await require("./workbench/regional.cjs")(runtime);
    await require("./workbench/nutrition.cjs")(runtime);
    await require("./workbench/replay.cjs")(runtime);
    await require("./workbench/classifiers.cjs")(runtime);
    await previewTests(PreviewPair);
    report.passed = true;
  } finally {
    native.close();
  }
}

main()
  .catch(error => {
    report.passed = false;
    report.error = error.stack;
    process.exitCode = 1;
    console.error(error.stack);
  })
  .finally(() => {
    report.finished = new Date().toISOString();
    report.caseCount = report.cases.length;
    if (previewsOnly)
      return console.log(
        JSON.stringify({
          kind: "source-preview-tests",
          passed: report.passed,
          cases: report.caseCount,
          assertions: report.assertions,
        })
      );
    const output = process.argv[4]
      ? path.resolve(process.argv[4])
      : path.join(root, "target/test-results/offline.json");
    fs.mkdirSync(path.dirname(output), { recursive: true });
    fs.writeFileSync(output, JSON.stringify(report, null, 2) + "\n");
    console.log(
      JSON.stringify(
        {
          passed: report.passed,
          cases: report.caseCount,
          assertions: report.assertions,
          nativeRequests: report.nativeRequests,
          wasmRequests: report.wasmRequests,
          maximumNumericDifference: report.maximumNumericDifference,
          report: output,
        },
        null,
        2
      )
    );
  });
