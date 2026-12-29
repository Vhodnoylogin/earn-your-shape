"use strict";
const assert = require("node:assert/strict");
const { report, test, check, equal, copy } = require("../support/checks.cjs");

module.exports = async function replay({ Simulation, config, kernel, wasm, base, both, sequence }) {
  await test("editing rules replays explicit work without accumulating it or trusting historic logs", async () => {
    const simulation = new Simulation(kernel, config, "himbo");
    for (let day = 1; day <= 10; day++) simulation.act("activity", { day, activity: "swim", units: 600 });
    const before = copy(simulation.snapshot(report.inputs.source)),
      edited = copy(config);
    edited.settings.rules.gain.chest = 0.6;
    const replay = simulation.reconfigured(edited);
    equal(
      simulation.snapshot(report.inputs.source),
      before,
      "Candidate editing leaves the preceding state/config/scenario untouched"
    );
    check(
      replay.result.regions.chest.condition > simulation.result.regions.chest.condition,
      "Edited growth visibly changes the retained scenario"
    );
    equal(replay.result.day, simulation.result.day, "Replaying does not append elapsed time");
    equal(
      replay.result.regions.legs,
      simulation.result.regions.legs,
      "An isolated rate edit leaves another region unchanged"
    );
    equal(
      replay.reconfigured(edited).result.state,
      replay.result.state,
      "Repeating the same edit does not accumulate training twice"
    );
    const reportCopy = replay.snapshot(report.inputs.source),
      restored = new Simulation(kernel, config, "himbo");
    restored.import(reportCopy);
    equal(restored.result.state, replay.result.state, "Editable report restores a verified replay and state");
    const tampered = copy(reportCopy);
    tampered.scenario.steps[0].day = 999;
    const restoredBefore = copy(restored.snapshot(report.inputs.source));
    ++report.assertions;
    assert.throws(() => restored.import(tampered));
    equal(
      restored.snapshot(report.inputs.source),
      restoredBefore,
      "Inconsistent replay import leaves prior result intact"
    );
    const anchored = copy(reportCopy);
    delete anchored.scenario;
    anchored.trace = [{ op: "activity", day: 0, units: 1e10 }];
    restored.import(anchored);
    equal(
      restored.result.state,
      replay.result.state,
      "Legacy reports anchor on authoritative bytes, not untrusted trace"
    );
    equal(restored.scenario.steps, [], "Missing history is not reconstructed");
    const anchoredEdit = restored.reconfigured(edited);
    equal(anchoredEdit.result.state, restored.result.state, "Editing a legacy anchor invents no past work");
  });
  await test("appending training reuses the current state and keeps failed batches private", async () => {
    const calls = [],
      counting = {
        request(request) {
          calls.push(request.op);
          return wasm(request);
        },
      };
    const session = new Simulation(counting, config, "himbo");
    for (let day = 1; day <= 10; day++) session.act("activity", { day, activity: "swim", units: 600 });
    const snapshot = () => session.snapshot(report.inputs.source),
      start = copy(snapshot());
    const canonical = session.reconfigured(config);
    calls.length = 0;
    const staged = session.forAppend();
    staged.act("activity", { day: 11, activity: "swim", units: 600 });
    equal(calls, ["activity"], "Adding one day does not rerun the first ten");
    canonical.act("activity", { day: 11, activity: "swim", units: 600 });
    equal(
      staged.snapshot(report.inputs.source),
      canonical.snapshot(report.inputs.source),
      "The entire trace matches replay"
    );
    ++report.assertions;
    assert.throws(() => staged.act("activity", { day: 12, activity: "swim", units: -1 }));
    staged.config.settings.rules.gain.chest = 0.8;
    staged.scenario.steps[0].units = 1;
    staged.trace[0].conditions.arms = 1;
    equal(snapshot(), start, "An aborted batch owns its configuration, steps, trace and state");
    for (const origin of [{ op: "decode" }, { op: "initial", config: {} }, { op: "advance", day: 2 }]) {
      const edited = copy(start);
      edited.scenario.origin = origin;
      ++report.assertions;
      assert.throws(() => session.import(edited));
      equal(snapshot(), start, "An invalid origin cannot replace the active session");
    }
    session.import(start);
    equal(
      session.forAppend().trace,
      canonical.trace.slice(0, -1),
      "An imported trace is rebuilt from verified steps"
    );
    session.setProfile("cbbe");
    equal(
      session.forAppend().trace,
      session.reconfigured(config).trace,
      "Profile changes preserve the original replay contract"
    );
    const legacy = copy(start);
    delete legacy.scenario;
    calls.length = 0;
    session.import(legacy);
    equal(calls, ["decode"], "An imported state needs only one decode");
    legacy.state[0] ^= 1;
    equal(session.scenario.origin.state, start.state, "Imported bytes are detached from the input object");
    calls.length = 0;
    session.import({ config });
    equal(calls, ["initial"], "A settings envelope does not build a disposable character");
  });
  await test("the 2048 step boundary is identical for manual actions and saved reports", async () => {
    // This exercises the JS command budget independently of native simulation speed.
    let calls = 0;
    const point = day => ({ state: [day], day, regions: {} });
    let batches = 0;
    const transport = {
      request({ op, day, state, steps }) {
        ++calls;
        if (op !== "sequence") return point(day ?? state[0]);
        ++batches;
        equal(steps.length, 16, "Each batch uses the full protocol limit");
        equal(state[0] + 1, steps[0].day, "Replay resumes at the previous endpoint");
        return { results: steps.map(step => point(step.day)) };
      },
    };
    const simulation = new Simulation(transport, {}, "test");
    equal(Simulation.maxSteps, 2048, "Existing reports keep their maximum length");
    for (let day = 1; day <= Simulation.maxSteps; day++) simulation.act("advance", { day });
    const full = simulation.snapshot("limit");
    equal(full.trace.length, Simulation.maxSteps, "Trace and operation storage are both bounded");
    const next = Simulation.fromReport(transport, "test", full);
    equal(batches, 128, "A full import uses one request per group of 16 steps");
    equal(next.result.state, [2048], "A full scenario can still be imported");
    const before = calls;
    ++report.assertions;
    assert.throws(() => next.act("advance", { day: 2049 }), /2048/);
    full.scenario.steps.push({ op: "advance", day: 2049 });
    ++report.assertions;
    assert.throws(() => next.import(full));
    equal(calls, before, "Neither rejection starts a partial replay");
    equal(next.result.state, [2048], "An overlong import cannot replace the previous state");
    next.act("initial", { day: 0 });
    equal(next.scenario.steps, [], "Reset remains available at the operation limit");
  });
    await test("ordered interaction quantities replay as exact native commands",async()=>{
      const cfg=copy(config);
      cfg.settings.nutrition.mode="standalone";
      cfg.settings.nutrition.foodPortion=1.25;
      const survival={available:false,enabled:false,hunger:0,wellFedThreshold:.2};
      const definition={steps:[
        {kind:"activity",activity:"swim",quantity:5,unit:"minutes"},
        {kind:"activity",activity:"melee",quantity:10,unit:"minutes",hitsPerMinute:12},
        {kind:"food",quantity:4},{kind:"wait",quantity:30}
      ],survival};
      const events=[
        {op:"activity",day:0,activity:"swim",units:300},
        {op:"activity",day:0,activity:"melee",units:120},
        ...Array.from({length:4},()=>({op:"feed",day:0,portions:1.25})),
        {op:"advance",day:30/1440}
      ];
      for(const profile of cfg.profiles.filter(profile=>profile.supported)){
        const mixed=sequence.replay(kernel,cfg,profile.id,definition);
        equal(mixed.scenario.steps,events.map(event=>({...event,survival})),"Transport preserves step order, workload and time");
        let result=(await both(base(profile.id,"initial",{config:cfg,day:0,survival}))).w;
        for(const {op,...extra} of events)result=(await both(base(profile.id,op,{config:cfg,state:result.state,survival,...extra}))).w;
        equal(mixed.result,result,"All resulting fields equal the separately constructed WASM replay after native comparison");
        equal(sequence.replay(kernel,cfg,profile.id,definition).result,mixed.result,"Running twice begins at the same initial body");
      }
      const explicit=copy(definition);
      explicit.steps[1]={kind:"activity",activity:"melee",quantity:120,unit:"events"};
      equal(sequence.replay(kernel,cfg,"himbo",explicit).result,sequence.replay(kernel,cfg,"himbo",definition).result,"Confirmed hits and the equivalent modeled cadence agree");
      const reversed=copy(explicit);
      reversed.steps[3].quantity=3*1440;
      const after=sequence.replay(kernel,cfg,"himbo",reversed);
      reversed.steps.unshift(reversed.steps.pop());
      const before=sequence.replay(kernel,cfg,"himbo",reversed);
      equal(after.result.day,before.result.day,"Both scenarios span the same game time");
      check(after.result.regions.arms.condition<before.result.regions.arms.condition,"Time before and after a workout has different consequences");
      for(const bad of [{kind:"food",quantity:1.5},{kind:"activity",activity:"melee",quantity:10,unit:"minutes",hitsPerMinute:0},{kind:"activity",activity:"swim",quantity:5,unit:"events"}]){
        ++report.assertions;assert.throws(()=>sequence.replay(kernel,cfg,"himbo",{steps:[explicit.steps[0],bad],survival}),/Шаг 2/);
      }
      ++report.assertions;assert.throws(()=>sequence.replay(kernel,cfg,"himbo",{steps:[{kind:"food",quantity:2048},explicit.steps[0]],survival}),/Шаг 2.*2048/);
    });
};
