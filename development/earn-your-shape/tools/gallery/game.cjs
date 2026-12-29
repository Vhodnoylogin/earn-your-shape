"use strict";
// Read only the selected screenshots, their hashes and the short public measurements.
const fs=require("node:fs"), path=require("node:path"), crypto=require("node:crypto");
const assert=require("node:assert/strict");
const [series,food,dest]=process.argv.slice(2).map(p=>path.resolve(p));
assert.ok(series && food && dest, "Expected series and food exports and a new gallery directory");
const sha=b=>crypto.createHash("sha256").update(b).digest("hex");
const source={series,food}, views={}, metrics={}, inputs=[];
const stages={series:["neutral","trained","rested"],food:["balanced","surplus"]};
let weight,seed,size;
for(const [kind,folder] of Object.entries(source)){
  const record=JSON.parse(fs.readFileSync(path.join(folder,"measurements.json"),"utf8"));
  assert.ok(Number.isFinite(record.weight));
  assert.match(record.seed,/^[0-9a-f]{64}$/);
  assert.equal(record.weight,weight??=record.weight,"Weight changed");
  assert.equal(record.seed,seed??=record.seed,"Different starting save");
  views[kind]=Object.keys(record.poses);
  assert.ok(views[kind].includes("front") && views[kind].includes("angle"));
  for(const view of views[kind]){
    assert.match(view,/^(front|angle|side|back|full)$/);
    const pose=record.poses[view];
    assert.ok(pose.length===6 && pose.every(Number.isFinite));
    for(const stage of stages[kind]){
      const label=stage+"-"+view;
      const name=label+".png", input=path.join(folder,name), png=fs.readFileSync(input);
      assert.equal(record.images[label],sha(png),"Changed frame "+label);
      assert.equal(png.readUInt32BE(0),0x89504e47);
      const dimensions=[png.readUInt32BE(16),png.readUInt32BE(20)];
      assert.equal(dimensions[0]*5,dimensions[1]*4);
      assert.deepEqual(dimensions,size??=dimensions);
      inputs.push({input,name,hash:record.images[label]});
      metrics[stage]=record.metrics[stage];
      assert.ok(Number.isFinite(metrics[stage]) && Math.abs(metrics[stage])<=1.001);
    }
  }
}
assert.equal(metrics.neutral,0);
assert.ok(metrics.trained>=.99 && metrics.rested<-.44);
assert.equal(metrics.balanced,0);
assert.ok(metrics.surplus>=.89);
assert.equal(new Set(inputs.map(i=>i.hash)).size,inputs.length);
fs.mkdirSync(dest);
fs.mkdirSync(path.join(dest,"frames"));
for(const {input,name,hash} of inputs){
  const output=path.join(dest,"frames",name);
  fs.copyFileSync(input,output,fs.constants.COPYFILE_EXCL);
  assert.equal(sha(fs.readFileSync(output)),hash);
}
for(const name of ["compare.css","compare.js","index.html"]){
  fs.copyFileSync(path.join(__dirname,"skyrim",name),path.join(dest,name),fs.constants.COPYFILE_EXCL);
}
const readback=JSON.stringify({weight,metrics,views});
fs.writeFileSync(path.join(dest,"metrics.js"),"window.LP_READBACK="+readback+";\n",{flag:"wx"});
console.log(inputs.length,"verified portraits",size,readback);
