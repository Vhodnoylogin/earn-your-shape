"use strict";
const { copy, check } = require("../support/checks.cjs");
class MockSdk {
  constructor(names = ["A", "B"]) {
    this.names = names;
    this.models = new Map([["foreign", { names: ["Other"], values: { Other: 0.75 } }]]);
    this.calls = [];
    this.counter = 0;
    this.failClose = new Set();
    this.failSet = false;
  }
  async request(method, params = {}) {
    this.calls.push({ method, params: copy(params) });
    if (this.hook) await this.hook(method, params);
    if (method === "previews.create") {
      const preview = "owned-" + ++this.counter,
        names = this.namesForCreate ? this.namesForCreate(this.counter) : this.names;
      this.models.set(preview, { names: names.slice(), values: {} });
      return { preview, name: params.name };
    }
    if (method === "previews.link") {
      check(
        params.previews.every(id => id.startsWith("owned-")),
        "Only owned handles linked"
      );
      return copy(params);
    }
    check(method.startsWith("previews."), "Only scoped SDK methods used");
    check(params.preview?.startsWith("owned-"), "Foreign/main model is never a target");
    const model = this.models.get(params.preview);
    check(model, "Handle exists");
    if (method === "previews.close") {
      if (this.failClose.has(params.preview)) throw new Error("Injected cleanup failure");
      this.models.delete(params.preview);
      return { closed: true };
    }
    if (method === "previews.morphs.get") return copy(model);
    if (method === "previews.morphs.set") {
      if (this.failSet) throw new Error("Injected write failure");
      for (const [name, value] of Object.entries(params.values))
        if (!model.names.includes(name) || !Number.isFinite(value)) throw new Error("Bad morph batch");
      Object.assign(model.values, params.values);
      return copy(model);
    }
    if (method === "previews.scene.get") return { shapes: [{ name: "Body" }] };
    if (method === "previews.geometry") {
      const amount = Object.values(model.values).reduce((sum, value) => sum + Math.abs(value), 0);
      return (
        this.geometry || {
          name: "Body",
          space: "model",
          vertices: [amount, 0, 0, 1, amount, 0],
          baseVertices: [0, 0, 0, 1, 0, 0],
          triangles: [],
          boneNames: [],
        }
      );
    }
    throw new Error("Unexpected SDK method: " + method);
  }
}
function deferred() {
  let resolve;
  const promise = new Promise(value => {
    resolve = value;
  });
  return { promise, resolve };
}

module.exports = { MockSdk, deferred };
