"use strict";
const { MockSdk } = require("./mock.cjs");
const { test, check, equal, rejected, copy } = require("../support/checks.cjs");

module.exports = async function previewWrites(PreviewPair) {
  await test("batch preserves unrelated sliders and rolls back both windows at a newer revision", async () => {
    for (const fault of ["none", "revision", "order", "missing", "value", "rollback"]) {
      const sdk = new MockSdk(),
        pair = new PreviewPair(sdk, ["previews.morphs.batch"]);
      const [left, right] = await pair.open("body", ["A"]);
      sdk.models.get(left).values.B = 0.125;
      sdk.models.get(right).values.B = 0.375;
      const original = sdk.request.bind(sdk),
        revisions = [];
      let current = true;
      sdk.request = async (method, params) => {
        if (method !== "previews.morphs.batch") return original(method, params);
        const { inputRevision: revision, updates } = params;
        revisions.push(revision);
        const reply = {
          revision,
          updates: updates.map(({ preview, values }) => {
            const model = sdk.models.get(preview);
            model.values = copy(values);
            return { preview, ...copy(model) };
          }),
        };
        if (revision === 2) {
          current = false;
          if (fault === "revision") reply.revision--;
          if (fault === "order") reply.updates.reverse();
          if (fault === "missing") reply.updates.pop();
          if (fault === "value") reply.updates[0].values.B = 0;
        }
        if (fault === "rollback" && revision === 3) reply.updates[1].values.A = 0.9;
        return reply;
      };
      check(await pair.apply({ A: 0.2 }));
      if (fault === "none") {
        equal(await pair.apply({ A: 0.75 }, () => current), false);
        equal(revisions, [1, 2, 3]);
        equal(sdk.models.get(left).values, { B: 0.125 });
        equal(sdk.models.get(right).values, { A: 0.2, B: 0.375 });
        equal(pair.applied, { A: 0.2 });
        await pair.close();
      } else {
        await rejected(() => pair.apply({ A: 0.75 }, () => current));
        equal(pair.handles, []);
      }
      equal(sdk.models.size, 1);
    }
  });
  await test("invalid or repeated preview IDs never alias the reference", async () => {
    for (const id of [null, "", " ", "owned-1"]) {
      const sdk = new MockSdk(),
        pair = new PreviewPair(sdk),
        request = sdk.request.bind(sdk);
      sdk.request = async (method, args) =>
        method === "previews.create" && sdk.counter === 1 ? { preview: id } : request(method, args);
      await rejected(() => pair.open("body", ["A"]));
      equal(
        sdk.calls.filter(call => call.method === "previews.close").map(call => call.params.preview),
        ["owned-1"],
        "Only the unique acquired handle is closed once"
      );
      check(!sdk.calls.some(call => call.method === "previews.link"), "Invalid pair never linked");
      equal(sdk.models.size, 1, "Foreign preview survives");
    }
  });
  await test("wrong or missing write acknowledgements cannot commit", async () => {
    for (const corrupt of [
      () => undefined,
      reply => ({ ...reply, preview: "owned-1" }),
      reply => ({ ...reply, names: ["a", "B"] }),
      reply => ({ ...reply, values: { A: false, B: 0.25 } }),
      reply => ({ ...reply, values: { B: 0.25 } }),
      reply => ({ ...reply, values: { A: 0.5 } }),
      reply => ({ ...reply, values: { A: 0.5, B: 0.25, C: 1 } }),
    ]) {
      const sdk = new MockSdk(),
        pair = new PreviewPair(sdk),
        request = sdk.request.bind(sdk);
      await pair.open("body", ["A"]);
      sdk.models.get("owned-2").values.B = 0.25;
      sdk.request = async (method, args) => {
        const reply = await request(method, args);
        return method === "previews.morphs.set" ? corrupt(reply) : reply;
      };
      await rejected(() => pair.apply({ A: 0.5 }));
      equal(pair.applied, null, "No false receipt");
      equal(pair.handles, [], "Uncertain pair disposed");
      equal(sdk.models.size, 1, "Foreign preview survives");
    }
  });
  await test("Morphbench omits zero sliders without losing other controls", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk),
      request = sdk.request.bind(sdk);
    await pair.open("body", ["A"]);
    const right = sdk.models.get("owned-2");
    right.values.B = 0.75;
    sdk.request = async (method, args) => {
      const reply = await request(method, args);
      if (method === "previews.morphs.set" && reply.values.A === 0) {
        delete reply.values.A;
        delete right.values.A;
      }
      return reply;
    };
    await pair.apply({ a: 0.5 });
    check(await pair.apply({ a: 0 }), "Missing zero entry is valid");
    equal(right.values, { B: 0.75 }, "Non-owned slider preserved");
    equal(pair.applied, { a: 0 }, "Published authored zero");
    await pair.close();
  });
  await test("editor cancellation during read or write cannot publish a stale result", async () => {
    for (const phase of ["previews.morphs.get", "previews.morphs.set"]) {
      const sdk = new MockSdk(),
        pair = new PreviewPair(sdk);
      const handles = await pair.open("body", ["A", "B"]);
      await pair.apply({ A: 0.1 });
      sdk.calls.length = 0;
      let current = true;
      sdk.hook = async method => {
        if (method === phase) current = false;
      };
      equal(await pair.apply({ B: 0.25 }, () => current), false, "Stale revision is not accepted");
      equal(pair.applied, { A: 0.1 }, "The previously confirmed form stays published");
      equal(pair.handles, handles, "A superseded editor draft keeps the same pair");
      equal(sdk.models.get(handles[1]).values.A, 0.1, "The removed output is restored");
      equal(sdk.models.get(handles[1]).values.B ?? 0, 0, "The new output is restored to zero");
      if (phase === "previews.morphs.get") {
        check(!sdk.calls.some(call => call.method === "previews.morphs.set"), "No stale write");
      } else
        equal(
          sdk.calls.filter(call => call.method === "previews.morphs.set").length,
          2,
          "One write and one rollback"
        );
      sdk.hook = null;
      check(await pair.apply({ B: 0.75 }), "The latest draft still commits on those handles");
      equal(pair.handles, handles);
      equal(sdk.models.get(handles[1]).values.A ?? 0, 0);
      equal(sdk.models.get(handles[1]).values.B, 0.75);
      equal(sdk.models.get(handles[0]).values, {}, "Reference stays neutral");
      await pair.close();
      equal(sdk.models.size, 1, "Foreign preview survives");
    }
  });
  await test("an unconfirmed rollback removes only the owned pair", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk),
      request = sdk.request.bind(sdk);
    await pair.open("body", ["A"]);
    let writes = 0,
      current = true;
    sdk.request = async (method, args) => {
      const reply = await request(method, args);
      if (method !== "previews.morphs.set") return reply;
      current = false;
      return ++writes === 2 ? { ...reply, values: { A: 0.5 } } : reply;
    };
    await rejected(() => pair.apply({ A: 0.5 }, () => current));
    equal(writes, 2, "An actual rollback was attempted");
    equal(pair.handles, []);
    equal(pair.applied, null);
    equal(sdk.models.size, 1, "Foreign preview survives");
  });
};
