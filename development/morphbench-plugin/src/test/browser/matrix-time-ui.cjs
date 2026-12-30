/* DOM + public-SDK checks of the installed matrix/time/comparison UI.
 * No archive installation, renderer internals, game/MO2 writes or user tabs.
 * Run only against the separately prepared private development host.
 */
"use strict";
const assert=require("node:assert/strict"),fs=require("node:fs"),path=require("node:path"),crypto=require("node:crypto");
const args={};for(let i=2;i<process.argv.length;i+=2){assert.ok(process.argv[i].startsWith("--")&&process.argv[i+1],"Use --name value pairs");args[process.argv[i].slice(2)]=process.argv[i+1];}
const root=path.resolve(__dirname,"../../.."),host=(args.url||"http://127.0.0.1:55572").replace(/\/$/,"");
assert.match(host,/^http:\/\/127\.0\.0\.1:\d+$/,"Use an explicit private loopback host");
const output=path.resolve(args.output||"target/evidence/ui");
require("./paths.cjs").checkEvidence(output);
const archive=path.resolve(args.zip||path.join(root,require("./paths.cjs").archive));
const playwright=require(args.playwright||process.env.LP_PLAYWRIGHT||"playwright");
const chrome=args.chrome||process.env.LP_CHROME;
const sha=bytes=>crypto.createHash("sha256").update(bytes).digest("hex");
fs.mkdirSync(output,{recursive:true});
const report={schema:1,kind:"actual-morphbench-matrix-time-ui",host,started:new Date().toISOString(),archive,archiveSha256:sha(fs.readFileSync(archive)),actualBrowserExecuted:false,gameLaunched:false,mo2FilesWritten:false,pluginInstalledByThisTest:false,tests:[],screenshots:[],console:[],pageErrors:[],failedRequests:[],failedResponses:[]};
const write=(name,value)=>fs.writeFileSync(path.join(output,name),JSON.stringify(value,null,2)+"\n");
const check=(name,evidence={})=>{report.tests.push({name,passed:true,...evidence});process.stdout.write(name+": passed\n");};
const near=(actual,expected,tolerance=1e-12)=>assert.ok(Math.abs(actual-expected)<=tolerance,`${actual} differs from ${expected}`);

const worldProjection = require("./world-projection.cjs");

async function run(){
 const registry=await(await fetch(host+"/api/addons")).json();
 const installed=registry.addons.find(addon=>addon.id==="living-physique");
 assert.ok(installed?.enabled&&installed.compatible,"Prepared plugin must already be enabled");
 assert.equal(installed.version,args.version||require("./paths.cjs").version,"Host has a different plugin version; this test never installs or updates it");
 report.plugin=installed;
 const build=JSON.parse(fs.readFileSync(path.join(path.dirname(archive),"build-report.json"),"utf8"));
 assert.equal(build.archiveSha256,report.archiveSha256);report.source=build.source;
 const context=await playwright.chromium.launchPersistentContext(path.join(output,"chromium-profile"),{executablePath:chrome,headless:true,viewport:{width:2560,height:1440},args:["--enable-unsafe-swiftshader"]});
 let sdk,owned=[];
 try{
  report.browser=context.browser()?.version();const page=context.pages()[0]||await context.newPage();
  page.on("console",m=>report.console.push({type:m.type(),text:m.text()}));page.on("pageerror",e=>report.pageErrors.push(e.stack||String(e)));
  page.on("requestfailed",r=>report.failedRequests.push({url:r.url(),error:r.failure()?.errorText}));page.on("response",r=>{if(r.status()>=400)report.failedResponses.push({url:r.url(),status:r.status()});});
  await page.goto(host+"/",{waitUntil:"domcontentloaded"});await page.locator("#addon-tab-living-physique").click();
  const iframe=page.locator("iframe.addon-frame");await iframe.waitFor({state:"visible"});const frame=await(await iframe.elementHandle()).contentFrame();
  await frame.waitForFunction(()=>document.getElementById("status")?.textContent.includes("WebAssembly готово"),null,{timeout:30000});report.actualBrowserExecuted=true;
  sdk=(method,params={})=>frame.evaluate(({method,params})=>MorphbenchAddon.request(method,params),{method,params});
  assert.deepEqual((await sdk("previews.list")).previews,[],"Start with no previews in this isolated browser session");
  report.hostInfo=await sdk("host.info");report.frameUrl=frame.url();report.frameSandbox=await iframe.getAttribute("sandbox");assert.equal(report.frameSandbox,"allow-scripts");
  assert.deepEqual(await frame.evaluate(()=>LivingPhysiqueCatalog.source),build.source,"Installed source pin must match the package build report");
  const mainBefore={scene:await sdk("scene.get"),morphs:await sdk("morphs.get"),view:await sdk("view.get")};
  const ui = require("./controls.cjs")(frame);
  const {click, select, tab, add, list, simulate} = ui;
  const {expand} = require("./paths.cjs");
  async function snapshot(name) {
    const data = await ui.snapshot();
    if (name) write(name + ".json",data);
    return data;
  }
  async function screenshot(name,locator){await locator.screenshot({path:path.join(output,name+".png")});const bytes=fs.readFileSync(path.join(output,name+".png"));report.screenshots.push({file:name+".png",sha256:sha(bytes),width:bytes.readUInt32BE(16),height:bytes.readUInt32BE(20)});}
  async function dryRun(snapshot,activity,units){return frame.evaluate(async({snapshot,activity,units})=>{const k=await LivingPhysiqueWorkbench.Kernel.create(LivingPhysiqueModule);return k.request({schema:1,op:"activity",config:snapshot.config,profile:snapshot.profile,state:snapshot.state,day:snapshot.result.day,activity,units});},{snapshot,activity,units});}
  async function readPairProjection(){
   const projected=[];
   for(const preview of owned){const view=(await sdk("previews.view.get",{preview})).state,scene=await sdk("previews.scene.get",{preview}),shapes=[];for(const shape of scene.shapes)shapes.push({...await sdk("previews.geometry",{preview,shape:shape.name}),visible:shape.visible});projected.push(worldProjection(shapes,view));}
   assert.equal(projected.length,2);near(projected[0].scale,projected[1].scale);projected[0].projectedOrigin.forEach((value,i)=>near(value,projected[1].projectedOrigin[i],1e-9));near(projected[0].yaw,projected[1].yaw);near(projected[0].pitch,projected[1].pitch);return projected;
  }

  await ui.mode("off");
  const neutral = await frame.evaluate(async () => {
    const kernel = await LivingPhysiqueWorkbench.Kernel.create(LivingPhysiqueModule);
    const sim = new LivingPhysiqueWorkbench.Simulation(kernel,
      {settings: LivingPhysiqueCatalog.settings, profiles: LivingPhysiqueCatalog.profiles}, "himbo");
    return sim.snapshot(LivingPhysiqueCatalog.source);
  });
  assert.equal(neutral.result.day, 0);
  assert.ok(Object.values(neutral.result.regions).every(r => r.condition === 0));
  await tab("matrix");
  await expand(frame, "activityPanel", "rulePanel");
  const order=["arms","shoulders","chest","core","back","legs"],matrix=await frame.locator("#activityMatrix tr").evaluateAll(nodes=>nodes.map(row=>({activity:row.dataset.activity,scale:Number(row.children[1].querySelector("input").value),cells:[...row.children].slice(3).map(c=>Number(c.querySelector("input").value))})));
  assert.equal(matrix.length,Object.keys(neutral.config.settings.activities).length);
  for(const row of matrix){const rule=neutral.config.settings.activities[row.activity];assert.equal(row.cells.length,6);row.cells.forEach((value,i)=>near(row.scale*value,rule.scale*(rule.regions[order[i]]||0),1e-10));}
  assert.equal(await frame.locator("#rules tr").count(),6);assert.match(await frame.locator("#rulesSummary").textContent(),/Лимит на область за день · 1/);assert.match(await frame.locator("#rulesSummary").textContent(),/Дней без спада · 1/);
  check("All configured activity matrix cells and regional rules are visible",{rows:matrix.length,columns:6});
  await screenshot("activity-matrix",frame.locator("#activityPanel"));
  const training = ["activity/swim", 10000];
  await list([training]);
  const prediction = await dryRun(neutral,"swim",10000);
  assert.ok(!await ui.field("results").isVisible());
  assert.deepEqual((await sdk("previews.list")).previews, []);
  await simulate();
  const trained = await snapshot("single-action");
  assert.deepEqual(trained.state,prediction.state);
  assert.equal(trained.result.day,0);
  assert.deepEqual(trained.result.effects.regions, prediction.effects.regions);
  check("Editing the list has no side effects and run reports exact C++ requested, accepted and capped loads");
  assert.ok(Object.values(trained.result.regions).every(r=>r.condition>0&&r.dailyLoad===1));
  const event=trained.trace.at(-1);assert.deepEqual({op:event.op,activity:event.activity,units:event.units,fromDay:event.fromDay,toDay:event.toDay,day:event.day},{op:"activity",activity:"swim",units:10000,fromDay:0,toDay:0,day:0});
  const cappedPrediction=await dryRun(trained,"swim",10000);assert.ok(Object.values(cappedPrediction.effects.regions).every(r=>r.acceptedLoad===0&&r.trainingDelta===0&&r.cappedLoad>0));
  await add(...training);await simulate();const capped=await snapshot("same-day-cap");assert.deepEqual(capped.state,trained.state);assert.ok(Object.values(capped.result.effects.regions).every(r=>r.acceptedLoad===0));
  check("Actions stay on the same day, export exact action metadata and respect six independent daily quotas");
  await add("wait",6);await simulate();const hours=await snapshot("six-hours");assert.equal(hours.result.day,.25);assert.ok(Object.values(hours.result.regions).every(r=>r.dailyLoad===1));
  assert.deepEqual(Object.values(hours.result.regions).map(r=>r.condition),Object.values(trained.result.regions).map(r=>r.condition));assert.ok(Object.values(hours.result.effects.regions).every(r=>r.decayDelta===0&&r.trainingDelta===0));
  assert.equal(hours.trace.at(-1).fromDay,0);assert.equal(hours.trace.at(-1).toDay,.25);
  await add("wait/days",1);await simulate();const nextDay=await snapshot("next-day");assert.equal(nextDay.result.day,1.25);assert.ok(Object.values(nextDay.result.regions).every(r=>r.dailyLoad===0));
  assert.ok(Object.values((await dryRun(nextDay,"swim",10000)).effects.regions).every(r => r.acceptedLoad > 0));
  check("Six game hours advance fractional time; +one day resets quota without adding training");
  await list([training]);await simulate();const graceStart=await snapshot("grace-start");
  await add("wait",24);await simulate();const graceEnd=await snapshot("grace-end");assert.equal(graceEnd.result.day,1);assert.deepEqual(Object.values(graceEnd.result.regions).map(r=>r.condition),Object.values(graceStart.result.regions).map(r=>r.condition));
  await add("wait/minutes",30);await simulate();const gracePassed=await snapshot("grace-passed");assert.ok(Object.values(gracePassed.result.effects.regions).every(r=>r.decayDelta<0&&r.trainingDelta===0));
  await add("wait/days",60);await simulate();const declined=await snapshot("below-baseline");assert.ok(Object.values(declined.result.regions).every(r=>r.condition<0));assert.ok(Object.values(declined.result.effects.regions).every(r=>r.decayDelta<0&&r.trainingDelta===0));
  assert.equal(await frame.locator("#effects tr").count(),6);assert.match(await frame.locator("#effectSummary").textContent(),/Бездействие/);assert.ok(await frame.locator("#timeline li").count()>1);
  check("Grace lasts exactly its configured day; later inactivity drops all trained regions below initial form");
  await expand(frame,"history");
  await screenshot("last-time-effect",frame.locator("#history"));
  await click("close");
  await select("profile","cbbe");
  await select("model",require("./paths.cjs").models(args.models).cbbe);
  const cbbe=await snapshot("cbbe-declined"),cbbeProfile=cbbe.config.profiles.find(p=>p.id==="cbbe");
  await tab("matrix");
  await expand(frame,"morphPanel");
  const armsRule=cbbeProfile.schema===2?cbbeProfile.matrices.athletic.rows.find(row=>row.output==="Arms"):cbbeProfile.morphs.find(row=>row.name==="Arms");assert.ok(armsRule.above.arms<0&&armsRule.below.arms>0);
  const armCells=await frame.locator("#morphMatrix tr").evaluateAll(nodes=>{const row=nodes.find(n=>n.firstChild.textContent==="Arms");return [...row.children].map(c=>[...c.querySelectorAll("input")].map(input=>Number(input.value)));});
  const signedArms=armCells[1];near(signedArms[0],armsRule.above.arms,1e-10);near(signedArms[1],armsRule.below.arms,1e-10);
  check("CBBE matrix preserves inverse signed Arms mapping instead of clamping coefficients to zero");
  await click("open");owned=(await sdk("previews.list")).previews.map(p=>p.preview);assert.equal(owned.length,2);
  await list([["wait/days", 1], ["activity/swim", 600]], 30);
  await simulate();
  const cbbeTrained=await snapshot("cbbe-trained");
  assert.equal(cbbeTrained.result.day,30);
  assert.ok(cbbeTrained.result.morphs.Arms < 0);
  assert.equal(cbbeTrained.trace.length,61);
  for(let day=1; day<=30; day++){
    const pause=cbbeTrained.trace[day*2-1], swim=cbbeTrained.trace[day*2];
    assert.equal(pause.fromDay,day-1);
    assert.equal(pause.toDay,day);
    assert.equal(swim.fromDay,day);
    assert.equal(swim.toDay,day);
    assert.equal(swim.units,600);
    assert.equal(swim.activity,"swim");
  }
  const cameraChecks=[{control:"automatic-after-training",projection:await readPairProjection()}];
  for(const [control,yaw,zoom,pan] of [["front",0,1.55,[0,0]],["side",90,1.55,[0,0]],["back",180,1.55,[0,0]],["front",0,1.55,[0,0]],["torso",0,2,[0,-24]]]){
   await click(control);const projection=await readPairProjection();near(projection[0].yaw,yaw);near(projection[0].zoom,zoom);projection[0].pan.forEach((n,i)=>near(n,pan[i]));cameraChecks.push({control,projection});
  }
  await sdk("previews.view.set",{preview:owned[1],zoom:.9,pan:[3,4]});await click("align");cameraChecks.push({control:"align-after-independent-camera-perturbation",projection:await readPairProjection()});
  assert.deepEqual((await sdk("previews.morphs.get",{preview:owned[0]})).values,{});
  check("Training and front/side/back/torso/align controls preserve equal world scale and projected origin",{cameraChecks});
  await screenshot("cbbe-trained-torso-pair",page.locator(".addon-preview-grid"));
  await tab("matrix");
  await screenshot("signed-cbbe-morph-matrix",frame.locator("#morphPanel"));
  await page.screenshot({path:path.join(output,"desktop-full-page.png"),fullPage:true});
  await page.setViewportSize({width:1280,height:1080});await frame.locator("#exportMatrix").scrollIntoViewIfNeeded();
  const layout=await frame.evaluate(()=>({width:innerWidth,clientWidth:document.documentElement.clientWidth,scrollWidth:document.documentElement.scrollWidth,tableScrolls:[...document.querySelectorAll(".table-scroll")].map(n=>({width:n.clientWidth,scrollWidth:n.scrollWidth}))}));
  assert.ok(layout.scrollWidth<=layout.clientWidth+1,"Tables must scroll within their containers, not overflow the page");
  await screenshot("narrow-matrix-and-controls",iframe);check("Narrow panel keeps tables contained and export reachable",{layout});
  await page.setViewportSize({width:2560,height:1440});await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
  await click("close");owned=[];assert.deepEqual((await sdk("previews.list")).previews,[]);
  assert.deepEqual({scene:await sdk("scene.get"),morphs:await sdk("morphs.get"),view:await sdk("view.get")},mainBefore);check("Owned previews close and main model, morphs and camera remain unchanged");
  assert.deepEqual(report.pageErrors,[]);assert.deepEqual(report.failedRequests,[]);assert.deepEqual(report.failedResponses,[]);
  assert.deepEqual(report.console.filter(m=>m.type==="error"),[]);report.passed=true;
 }finally{
  if(sdk)for(const preview of owned)try{await sdk("previews.close",{preview});}catch(e){(report.cleanupErrors??=[]).push(String(e));}
  await context.close();
 }
}
run().catch(e=>{report.passed=false;report.error=e.stack||String(e);process.exitCode=1;}).finally(()=>{report.finished=new Date().toISOString();write("matrix-time-ui.json",report);process.stdout.write(JSON.stringify({passed:report.passed,tests:report.tests.length,report:path.join(output,"matrix-time-ui.json"),error:report.error||null},null,2)+"\n");});
