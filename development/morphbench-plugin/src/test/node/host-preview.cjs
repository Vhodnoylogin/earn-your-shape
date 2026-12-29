'use strict';
const assert=require('node:assert/strict'),vm=require('node:vm'),path=require('node:path'),fs=require('node:fs'),crypto=require('node:crypto');
if (!process.argv[2]) throw new Error('Pass the path to a trusted Morphbench source checkout.');
const application=path.resolve(process.argv[2],'development/src/main/application/morphbench');
const scripts=['development/src/main/application/web/js','src/main/web/js'].map(dir=>path.resolve(process.argv[2],dir)).find(dir=>fs.existsSync(path.join(dir,'addon_session.js')));
const wb=path.resolve(__dirname,'../../main/web/workbench.js');
const {PreviewPair}=require(wb);
const source={};
function sha(file){return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex')}
source.workbench=sha(wb);
for (const file of ["morphs.js", "preview/catalog.js", "preview/camera.js", "preview/pair.js", "preview/framing.js", "preview/geometry.js"])
  source[file] = sha(path.join(path.dirname(wb), file));
// The host reads its helpers and translated strings from the common page
// bootstrap. Feed real core.js an empty page payload like an isolated iframe.
globalThis.document={getElementById(id){assert.equal(id,'mb-data');return {textContent:'{"texts":{},"settings":{},"names":{}}'};}};
for (const file of ['core','shapes','bench','addon_session','addons','addon_previews','addon_preview_host']){
 const subfolder=({core:'common',shapes:'morphs',bench:'gui'})[file]||'plugins';
 const p=path.join(scripts||path.join(application,subfolder),file+'.js');
 if(file==='core'&&!fs.existsSync(p))continue;
 source[file]=sha(p);
 vm.runInThisContext(fs.readFileSync(p,'utf8'),{filename:p});
}
if(!source.core)globalThis.T={};
const identity={frame:{contentWindow:{}},identifier:'lp',generation:'g'};
identity.source=identity.frame.contentWindow;
const owner=Object.assign(Object.create(AddonHost.prototype),{
  frame:identity.frame,active:'lp',generation:'g',app:{bench:{settings:{addonMaxPreviews:4,addonPreviewLoadTimeoutMs:1000},server:{root:'synthetic'}}},
  failure:code=>new Error(code),notify(){},json:async endpoint=>endpoint==='/api/addons'?{addons:[{id:'lp',enabled:true,compatible:true,generation:'g'}]}:{}
});
const sourceBatch=typeof AddonPreviewHost.prototype.applyMorphPair==='function';
const realSurface=AddonPreviewSurface;
const fakeDOM=class {
 constructor(){
  const bench=Object.assign(Object.create(BenchMirror.prototype),{
   summary:{},_payload:{},visible_shapes:()=>['shape'],_morphNames:new Set(['Muscle','Body','Foreign']),morphList:['Muscle','Body','Foreign'],
   _sliders:new Map(),shapes:new Map([['shape',{count:1,base:new Float32Array(3),pos:new Float32Array(3),boneNames:[],tris:[]}]]),
   deltas:Object.fromEntries(['Muscle','Body','Foreign'].map((name,k)=>[name,{shape:Object.assign(Object.create(Deltas.prototype),{indices:[0],offsets:[0,1,2].map(i=>i===k?2:0)})}])),
   addon_view:()=>({state:{yaw:0,pitch:0}}),addon_set_view:()=>({state:{yaw:0,pitch:0}})
  });
  Object.assign(this,{bench,refreshPositions(){},requestDraw(){},dispose(){this.disposed=true;}});
 }
};
Object.setPrototypeOf(fakeDOM.prototype,realSurface.prototype);
AddonPreviewSurface=fakeDOM;
const host=new AddonPreviewHost(owner);
host.ensureStage=()=>{};host.restoreStage=()=>{};
const sdk={async request(method,params){return structuredClone(await host.request(method,structuredClone(params),identity,Date.now()));}};
(async()=>{
 const pair=new PreviewPair(sdk),[l,r]=await pair.open('body',['muscle','BODY']);
 assert.notEqual(l,r);
 const get=id=>sdk.request('previews.morphs.get',{preview:id});
 const vertices=async id=>(await sdk.request('previews.geometry',{preview:id,shape:'shape'})).vertices;
 await sdk.request('previews.morphs.set',{preview:r,values:{Foreign:.125}});
 assert.equal(await pair.apply({muscle:.3,body:-.75}),true);
 assert.deepEqual((await get(l)).values,{});
 assert.deepEqual((await get(r)).values,{Muscle:.3,Body:-.75,Foreign:.125});
 assert.deepEqual(await vertices(l),[0,0,0]);
 assert.deepEqual(await vertices(r),[Math.fround(.6),-1.5,.25]);
 const after=await vertices(r);
 assert.equal(await pair.apply({muscle:0}),true);
 assert.deepEqual((await get(r)).values,{Foreign:.125});
 assert.deepEqual(await vertices(r),[0,0,.25]);
 assert.deepEqual(pair.applied,{muscle:0});
 const beforeClose=await get(r);
 await pair.close();
 assert.equal(host.items.size,0);
 const stale=new PreviewPair(sdk,sourceBatch?['previews.morphs.batch']:[]);
 const handles=await stale.open('body',['muscle']);
 assert.equal(await stale.apply({muscle:.3}),true);
 const confirmed=await vertices(handles[1]);
 let current=true;
 const original=sdk.request;
 sdk.request=async(method,params)=>{const result=await original(method,params);if(method===(sourceBatch?'previews.morphs.batch':'previews.morphs.set'))current=false;return result};
 assert.equal(await stale.apply({muscle:1},()=>current),false);
 assert.equal(host.items.size,2);
 assert.deepEqual(stale.handles,handles);
 assert.deepEqual(stale.applied,{muscle:.3});
 assert.deepEqual(await vertices(handles[1]),confirmed);
 await stale.close();
 assert.equal(host.items.size,0);
 sdk.request=original;
 const sourceSnapshot=sourceBatch&&typeof AddonPreviewHost.prototype.snapshot==='function';
 if(sourceSnapshot){
  const atomic=new PreviewPair(sdk,['previews.morphs.batch','previews.snapshot']);
  const windows=await atomic.open('body',['muscle']);
  await atomic.apply({muscle:.25});
  const report=await atomic.measure();
  assert.equal(report.inputRevision,1);
  assert.equal(report.shapes[0].maxDisplacement,.5);
  assert.equal(report.shapes[0].changed,1);
  await sdk.request('previews.morphs.set',{preview:windows[0],values:{Foreign:1}});
  await assert.rejects(()=>atomic.measure(),/staleRevision/);
  await atomic.apply({muscle:.5});
  assert.equal((await atomic.measure()).inputRevision,2);
  await atomic.close();
  assert.equal(host.items.size,0);
 }

 console.log(JSON.stringify({passed:true,source,realHost:'AddonPreviewHost.request, BenchMirror._stageSliderEntries, addon_session, Deltas.applyTo, AddonPreviewSurface.perform',simulated:'one synthetic vertex, DOM, renderer, camera, discovery and iframe transport',after,beforeClose,rollbackVerified:true,sourceBatch,sourceSnapshot},null,2))
})().catch(err=>{console.error(err);process.exitCode=1});
