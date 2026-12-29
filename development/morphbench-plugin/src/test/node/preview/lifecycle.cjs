"use strict";
const { MockSdk, deferred } = require("./mock.cjs");
const { test, check, equal, rejected } = require("../support/checks.cjs");

module.exports = async function previewLifecycle(PreviewPair) {
  await test("animation patches only the right model and rejects incomplete replies and stale writers", async () => {
    const sdk = new MockSdk(), pair = new PreviewPair(sdk);
    const [left, right] = await pair.open("body", ["A"]);
    sdk.models.get(left).values.B = .25;
    sdk.models.get(right).values.B = .5;
    await pair.apply({A: 0});
    const draw = await pair.beginMotion();
    const count = sdk.calls.length;
    await draw({A: 0});
    equal(sdk.calls.length, count, "Plateaus do not queue redundant host writes");
    await draw({A: .25});
    await draw({A: -.5});
    equal(sdk.models.get(right).values, {A: -.5, B: .5}, "Only animated outputs are patched");
    equal(sdk.models.get(left).values, {B: .25}, "Reference retains the user's other slider");
    await pair.apply({A: 1});
    await rejected(() => draw({A: .9}), /изменилась/);
    equal(sdk.models.get(right).values.A, 1, "A late frame cannot overwrite the final result");
    const broken = await pair.beginMotion();
    const original = sdk.request.bind(sdk);
    sdk.request = async (method, params) => {
      const answer = await original(method,params);
      if (method === "previews.morphs.set") delete answer.values.B;
      return answer;
    };
    await rejected(() => broken({A: .5}), /не подтвердил/);
    equal(pair.handles, [], "An unconfirmed partial write closes just this pair");
    equal([...sdk.models.keys()], ["foreign"], "Foreign model survives failed playback");
  });
  await test("morph identities bind to each TRI spelling and retain the authored desired snapshot", async () => {
    const sdk = new MockSdk();
    sdk.namesForCreate = index => (index === 1 ? ["Muscle"] : ["MUSCLE"]);
    const pair = new PreviewPair(sdk);
    await pair.open("body", ["mUsClE"]);
    pair.validateNames(["muscle"]);
    await pair.apply({ mUsClE: 0.25 });
    equal(sdk.models.get("owned-1").values, {}, "Reference stays neutral");
    equal(sdk.models.get("owned-2").values, { MUSCLE: 0.25 }, "SDK receives the result TRI's exact spelling");
    equal(pair.applied, { mUsClE: 0.25 }, "Displayed desired snapshot preserves authored spelling");
    const writes = sdk.calls.filter(call => call.method === "previews.morphs.set").length;
    await rejected(() => pair.apply({ Muscle: 0.5, muscle: 0 }));
    equal(
      sdk.calls.filter(call => call.method === "previews.morphs.set").length,
      writes,
      "Ambiguous desired values never write"
    );
    await pair.apply({ muscle: 0 });
    equal(sdk.models.get("owned-2").values, { MUSCLE: 0 }, "Zero clears the same bound morph identity");
    equal(pair.applied, { muscle: 0 }, "Zero desired snapshot remains coherent");
    await pair.close();
    equal(sdk.models.size, 1, "Only the foreign preview remains");
  });
  await test("cached TRI indexes are isolated by preview and discarded on close", async () => {
    const sdk = new MockSdk(["Arm", "Back"]),
      pair = new PreviewPair(sdk);
    await pair.open("old", ["arm"]);
    pair.validateNames(["arm"]).clear();
    await pair.apply({ ARM: 0.2 });
    equal(sdk.models.get("owned-2").values, { Arm: 0.2 }, "External validation cannot mutate internal aliases");
    sdk.models.get("owned-2").names = ["Back", "Arm"];
    await rejected(() => pair.apply({ ARM: 0.3 }));
    equal(pair.handles, [], "Host name order drift closes the stale pair");
    sdk.names = ["Leg"];
    await pair.open("new", ["leg"]);
    await rejected(() => pair.apply({ arm: 0.8 }));
    await pair.apply({ leg: 0.4 });
    equal(sdk.models.get("owned-4").values, { Leg: 0.4 }, "The reopened model has a fresh index");
    await pair.close();
  });
  await test("a smaller profile clears only previously applied morphs in the result preview", async () => {
    const sdk = new MockSdk(["Arm", "Back", "Unrelated"]),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["arm", "back"]);
    const result = sdk.models.get("owned-2");
    result.values.Unrelated = 0.75;
    await pair.apply({ arm: 0.25, back: 0.5 });
    await pair.apply({ ARM: 0.1 });
    equal(
      result.values,
      { Unrelated: 0.75, Arm: 0.1, Back: 0 },
      "Removed output is cleared without resetting unrelated sliders"
    );
    equal(pair.applied, { ARM: 0.1 }, "Applied snapshot contains only the currently authored outputs");
    equal(sdk.models.get("owned-1").values, {}, "Reference stays neutral");
    await pair.close();
  });
  await test("ambiguous actual TRI morph identities fail before any morph write", async () => {
    for (const names of [
      ["Muscle", "muscle"],
      ["Muscle", "Muscle"],
    ]) {
      const sdk = new MockSdk();
      sdk.namesForCreate = index => (index === 1 ? ["Muscle"] : names);
      const pair = new PreviewPair(sdk);
      await rejected(() => pair.open("body", ["Muscle"]));
      check(!sdk.calls.some(call => call.method === "previews.morphs.set"), "Ambiguous model is never written");
      equal(pair.handles, [], "Failed binding closes owned handles");
      equal(sdk.models.size, 1, "Foreign preview survives");
    }
  });
  await test("owned comparison preserves the neutral world scale",async()=>{
    const sdk=new MockSdk(),request=sdk.request.bind(sdk),cameras=new Map();
    let event, writes=0;
    const revisions=new Map();
    sdk.on=(topic,fn)=>{equal(topic,"previews.view.changed");event=fn;};
    const notify=(preview,state,source=preview,revision=(revisions.get(preview)||0)+1)=>{
      revisions.set(preview,Math.max(revision,revisions.get(preview)||0));
      event({preview,source,revision,state});
    };
    sdk.request=async(method,params={})=>{
      if(method==="previews.view.get")return {state:cameras.get(params.preview)||{yaw:0,pitch:0,zoom:1,pan:[0,0],focus:null,colliders:false}};
      if(method==="previews.view.set"){
        const {preview,...changes}=params;
        const state={...cameras.get(preview),...changes,pan:changes.pan.map(Math.fround)};
        cameras.set(preview,state);
        if(++writes>8)throw new Error("Unbounded camera echo");
        notify(preview,state);
        return {state};
      }
      if(method==="previews.geometry"){
        const changed=params.preview==="owned-2";
        return {vertices:changed?[2,0,0,5,0,0,2,0,3]:[0,0,0,1,0,0,0,0,1],triangles:[0,1,2]};
      }
      return request(method,params);
    };
    const pair=new PreviewPair(sdk);await pair.open("body",["A"]);await pair.apply({A:0.5});
    await pair.frame();
    equal(cameras.get("owned-1"),{yaw:0,pitch:0,zoom:1,pan:[0,0]},"Neutral camera remains the reference");
    equal(cameras.get("owned-2"),{yaw:0,pitch:0,zoom:3,pan:[-3,1]},"Deformed-cloud auto-fit is compensated in world coordinates");
    const [left,right]=pair.handles;
    const gesture={yaw:0,pitch:0,zoom:1.75,pan:[.2,2.45]};
    notify("foreign",gesture);
    notify(left,gesture,right);
    notify(left,{...gesture,zoom:1.1});
    notify(left,gesture);
    notify(left,{...gesture,zoom:5},left,2);
    await pair.queue;
    equal(writes,3,"Foreign views, linked echoes and stale or superseded gestures do not write");
    equal(cameras.get(right),{yaw:0,pitch:0,zoom:5.25,pan:[Math.fround(-2.8),Math.fround(3.45)]});
    notify(right,{...gesture,zoom:6,pan:[-2,1]});
    await pair.queue;
    equal(cameras.get(left),{yaw:0,pitch:0,zoom:2,pan:[1,0]},"Either preview can drive world framing");
    notify(left,gesture);
    await pair.close();equal(sdk.models.size,1,"Camera work leaves no owned preview leak");
    notify(right,gesture);
    await pair.queue;
    equal(writes,4,"Pending camera work is fenced on close");
    await rejected(()=>pair.frame());
  });
  await test("scoped pair writes and documented flat geometry", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body_1.nif", ["A", "B"]);
    await pair.apply({ A: 0.25, B: 0 });
    equal(sdk.models.get("owned-1").values, {}, "Reference preview remains neutral");
    equal(sdk.models.get("owned-2").values, { A: 0.25, B: 0 }, "Result preview receives full profile");
    const measurement = await pair.measure();
    equal(measurement.resource, "body_1.nif", "Geometry report names the actual opened resource");
    equal(measurement.shapes[0].vertices, 2, "Flat XYZ arrays count vertices, not scalars");
    equal(measurement.shapes[0].changed, 2, "Both displaced vertices measured");
    equal(measurement.shapes[0].maxDisplacement, 0.25, "Maximum displacement");
    equal(measurement.shapes[0].rmsDisplacement, 0.25, "RMS divides by vertex count");
    await pair.close();
    equal(pair.handles, [], "Owned pair closed");
    equal(pair.resource, null, "Closed preview clears resource metadata");
    equal(
      sdk.models.get("foreign"),
      { names: ["Other"], values: { Other: 0.75 } },
      "Foreign preview remains untouched"
    );
  });
  await test("missing profile morph rejects before any write", async () => {
    const sdk = new MockSdk();
    sdk.namesForCreate = index => (index === 1 ? ["A", "B"] : ["A"]);
    const pair = new PreviewPair(sdk);
    await rejected(() => pair.open("body_1.nif", ["A", "B"]));
    check(!sdk.calls.some(call => call.method === "previews.morphs.set"), "No partial profile write");
    equal(pair.handles, [], "Failed opening cleans only its previews");
    equal(sdk.models.size, 1, "Foreign handle survives");
  });
  await test("invalid batch is atomic", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A", "B"]);
    await rejected(() => pair.apply({ A: 0.5, Missing: 0.5 }));
    equal(sdk.models.get("owned-2").values, {}, "Valid member is not applied when another is invalid");
    check(!sdk.calls.some(call => call.method === "previews.morphs.set"), "Invalid batch stays outside host");
    await pair.close();
  });
  await test("queued apply invalidated by close", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A"]);
    const applying = pair.apply({ A: 0.5 }),
      closing = pair.close();
    await rejected(() => applying);
    await closing;
    check(!sdk.calls.some(call => call.method === "previews.morphs.set"), "Stale queued apply never writes");
    equal(pair.handles, [], "Close completes");
  });
  await test("in-flight apply invalidated and cleaned", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A"]);
    const entered = deferred(),
      release = deferred();
    sdk.hook = async method => {
      if (method === "previews.morphs.set") {
        entered.resolve();
        await release.promise;
      }
    };
    const applying = pair.apply({ A: 0.5 });
    await entered.promise;
    const closing = pair.close();
    release.resolve();
    await rejected(() => applying);
    await closing;
    equal(pair.handles, [], "In-flight stale result disposed");
    equal(pair.applied, null, "No stale apply acknowledgement");
    equal(sdk.models.size, 1, "Foreign handle survives race");
  });
  await test("cleanup failure retains exact owned handle for retry", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A"]);
    sdk.failClose.add("owned-1");
    await rejected(() => pair.close());
    equal(pair.handles, ["owned-1"], "Failed cleanup retains ownership");
    equal(pair.names, [], "Failed closure cannot be written");
    sdk.failClose.clear();
    await pair.close();
    equal(pair.handles, [], "Retry closes retained owner");
    equal(sdk.models.size, 1, "Only foreign preview remains");
  });
  await test("write failure closes owned pair", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A"]);
    sdk.failSet = true;
    await rejected(() => pair.apply({ A: 0.5 }));
    equal(pair.applied, null, "Failed write not acknowledged");
    equal(pair.handles, [], "Uncertain pair disposed");
    equal(sdk.models.size, 1, "Foreign handle remains");
  });
  await test("open cancelled during asynchronous creation", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk),
      entered = deferred(),
      release = deferred();
    sdk.hook = async method => {
      if (method === "previews.create") {
        entered.resolve();
        await release.promise;
      }
    };
    const opening = pair.open("body", ["A"]);
    await entered.promise;
    const closing = pair.close();
    release.resolve();
    await rejected(() => opening);
    await closing;
    equal(pair.handles, [], "Cancelled created handle cleaned");
    equal(sdk.models.size, 1, "No owned preview leaked");
  });
  await test("geometry changes during read invalidate measurement", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A"]);
    await pair.apply({ A: 0.25 });
    sdk.hook = async (method, params) => {
      if (method === "previews.geometry") sdk.models.get(params.preview).values.A = 0.5;
    };
    await rejected(() => pair.measure());
    await pair.close();
  });
  await test("malformed geometry rejected", async () => {
    const sdk = new MockSdk(),
      pair = new PreviewPair(sdk);
    await pair.open("body", ["A"]);
    await pair.apply({ A: 0.25 });
    for (const geometry of [
      { vertices: [0, 0], baseVertices: [0, 0] },
      { vertices: [0, 0, 0], baseVertices: [0, 0] },
      { vertices: [0, NaN, 0], baseVertices: [0, 0, 0] },
      { vertices: [[0, 0, 0]], baseVertices: [[0, 0, 0]] },
    ]) {
      sdk.geometry = geometry;
      await rejected(() => pair.measure());
    }
    await pair.close();
  });
};
