/* Mount the shipped controls over real LP WASM. No DOM library or game needed. */
"use strict";
const assert=require("node:assert/strict"), path=require("node:path");
if(!process.argv[2])throw new Error("Pass the folder of the built regional MorphBench editor");
const root=path.resolve(process.argv[2]);
const {Simulation,Kernel}=require(path.join(root,"workbench.js"));
const {ConfigEditor}=require(path.join(root,"editor.js"));
require(path.join(root,"catalog.js"));

class Element {
  constructor(tag){
    this.tag=tag;this.dataset={};this.children=[];this.events={};this.classList={toggle(){}};
  }
  append(...children){
    for(const child of children){
      if(child.tag==="fragment")this.append(...child.children);
      else {child.parentElement=this;this.children.push(child);}
    }
  }
  replaceChildren(...children){this.children=[];this.append(...children);}
  setAttribute(key,value){this[key]=value;}
  getAttribute(key){return this[key];}
  addEventListener(key,handler){(this.events[key]??=[]).push(handler);}
  emit(key){for(const action of this.events[key])action();}
  all(){return [this,...this.children.flatMap(child=>child.all())];}
}
const elements={};
const get=id=>elements[id]??=new Element(id);
const labels=new Proxy({},{get:(_,key)=>key});
globalThis.document={
  getElementById:get,createElement:key=>new Element(key),createDocumentFragment:()=>new Element("fragment"),
  querySelectorAll(key){
    assert.equal(key,"[data-per-unit]");
    return get("activityMatrix").all().filter(node=>Object.hasOwn(node.dataset,"perUnit"));
  }
};
globalThis.Option=class extends Element{
  constructor(title,value){super("option");this.textContent=title;this.value=value;}
};

async function examine(kernel,config,family){
  let sim=new Simulation(kernel,config,family);
  const survival={available:false,enabled:false,hunger:0,wellFedThreshold:.2};
  sim.act("initial",{day:0,survival});
  assert.deepEqual(sim.reconfigured(config).trace,sim.trace);
  sim.act("activity",{day:1,activity:"archery",units:40});
  const editor=new ConfigEditor({
    simulation:()=>sim,
    validate:async (config,current)=>{
      const next=sim.reconfigured(config);
      if(current())sim=next;
    }
  });
  const field=name=>editor.bindings.find(b=>b.input.dataset.setting===name).input;
  const value=name=>field("activity.archery."+name);
  const reset=name=>value(name).parentElement.parentElement.children.find(child=>child.tag==="button");
  const mount=()=>editor.mount(sim,sim.describe(),labels,{},{});
  const edit=async (input,number,valid=true)=>{
    input.value=String(number);input.emit("input");
    assert.equal(await editor.flush(),valid);
  };
  mount();
  assert.equal(get("activityHead").children[0].children.length,15);
  assert.equal(get("morphHead").children[0].children.length,15);
  assert.equal(get("muscleHint").hidden,false);
  assert.equal(get("rules").children.length,6);
  const first=sim.result.state.slice();
  assert.equal(first.length,336);
  assert.equal(reset("biceps").disabled,true);
  await edit(value("arms"),.4);
  assert.equal(value("biceps").value,"0.4");
  assert.equal(value("triceps").value,"0.1");
  assert.equal(sim.config.settings.activities.archery.muscles,undefined);
  const parent=sim.result.state.slice();
  assert.notDeepEqual(first,parent);
  await edit(value("triceps"),.9);
  assert.equal(reset("triceps").disabled,false);
  assert.deepEqual(sim.config.settings.activities.archery.muscles,{triceps:.9});
  assert.ok(sim.result.regions.triceps.condition>sim.result.regions.biceps.condition);
  mount(); // Imported overrides must be just as reversible as newly created ones.
  await edit(value("arms"),.5);
  assert.equal(value("triceps").value,"0.9");
  await edit(value("triceps"),1.1,false);
  assert.deepEqual(sim.config.settings.activities.archery.muscles,{triceps:.9});
  reset("triceps").emit("click");
  assert.equal(await editor.flush(),true);
  assert.equal(value("triceps").value,"0.125");
  assert.equal(sim.config.settings.activities.archery.muscles,undefined);
  assert.equal(reset("triceps").disabled,true);
  await edit(value("arms"),.4);
  assert.deepEqual(sim.result.state,parent);
  await edit(value("arms"),.7);
  assert.deepEqual(sim.result.state,first);
  assert.deepEqual(sim.trace[0].survival,survival);
  const rows=sim.config.profiles.find(p=>p.id===family).matrices.athletic.rows;
  const row=rows.find(row=>Object.hasOwn(row.above??{},"forearms"));
  const key="morph."+row.output+".above.forearms";
  await edit(field(key),.125);
  const changed=sim.describe().morphMatrix.rows.find(r=>r.name===row.output);
  assert.equal(changed.above[8],.125);
  assert.deepEqual(sim.result.state,first);
  const replay=new Simulation(kernel,config,family);
  replay.import(sim.snapshot({}));
  assert.deepEqual(replay.result.morphs,sim.result.morphs);
}

(async()=>{
  const kernel=await Kernel.create(require(path.join(root,"kernel.js")));
  const {settings,profiles: standard,regional,source}=globalThis.LivingPhysiqueCatalog;
  const profiles=standard.map(profile=>regional[profile.id] || profile);
  const families=Object.keys(source.regionalProfiles);
  assert.ok(families.length);
  for(const family of families)await examine(kernel,{settings,profiles},family);
  console.log("Regional editor form, inheritance, recovery, scenario replay and export OK",families);
})().catch(error=>{console.error(error);process.exitCode=1;});
