"use strict";
const assert = require("node:assert/strict");
const { report, test, check, equal, copy, numericCompare } = require("../support/checks.cjs");

module.exports = async function regional({ Simulation, config, kernel, base, both, native, wasm, invalid }) {
  await test("regional training, limits and portable checkpoints",async()=>{
    const regional=copy(config);
    const profile=regional.profiles.find(p=>p.id==="himbo");
    const rows=profile.matrices.athletic.rows;
    const front=rows.find(row=>row.output==="ArmsBiceps");
    front.above={biceps:front.above.arms};
    const back=rows.find(row=>row.output==="ArmsBicepsBack");
    back.above={triceps:back.above.arms};
    const request=(op,options={})=>base("himbo",op,{config:regional,...options});
    const descriptor=(await both(request("describe"))).w;
    equal(descriptor.regionOrder.slice(6),["biceps","triceps","forearms","lats","calves","glutes"],"Extra columns");
    equal(descriptor.muscleParents.calves,"legs","Inherited rule");
    const initial=(await both(base("himbo","initial",{day:2}))).w;
    equal(initial.state.length,192,"No regional profile still uses v2");
    let state=initial.state;
    for(const [activity,units] of [["archery",64],["block",17],["swim",40],["sneak",120]]){
      const {n,w}=await both(request("activity",{day:2,state,activity,units}));
      equal(w.state.length,336,"Regional state size");
      equal(w.effects.regions.biceps.acceptedLoad,n.effects.regions.biceps.acceptedLoad,"Identical resolved quota");
      if(activity==="archery")check(w.regions.biceps.condition>w.regions.triceps.condition,"Bow load");
      const loaded=await native.request(request("decode",{state:w.state}));
      equal(loaded.state,w.state,"Native accepts WASM state exactly");
      equal(wasm(request("decode",{state:n.state})).state,n.state,"WASM accepts native state exactly");
      state=w.state;
    }
    const expired=(await both(request("advance",{state,day:20}))).w;
    check(expired.regions.biceps.condition<0,"Regional idle decline");
    const forged=state.slice();forged[200]^=1;
    await invalid(request("decode",{state:forged}));
    regional.settings.maleProfile="cbbe";
    const sim=new Simulation(kernel,regional,"cbbe");
    sim.act("activity",{day:0,activity:"archery",units:24});
    equal(sim.result.state.length,192,"Dormant profile stays dormant");
    for(const id of ["himbo","cbbe"]){
      sim.setProfile(id);
      const fresh=new Simulation(kernel,regional,id);
      fresh.import(sim.snapshot(report.inputs.source));
      equal(fresh.result.state,sim.result.state,"Switching regional editor modes remains replayable");
    }
    regional.settings.activities.archery.muscles={forearms:2};
    await invalid(request("describe"));
  });
};
