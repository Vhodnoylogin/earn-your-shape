"use strict";
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {pathToFileURL,fileURLToPath}=require("node:url");
const {chromium}=require(process.env.LP_PLAYWRIGHT||"playwright");
const folder=path.resolve(process.argv[2]);
const url=pathToFileURL(path.join(folder,"index.html"));
const states=["neutral","trained","rested","balanced","surplus"];

(async()=>{
 const browser=await chromium.launch({headless:true,executablePath:process.env.LP_CHROME});
 const errors=[];
 try{
  const page=await browser.newPage({viewport:{width:1390,height:920}});
  page.on("pageerror",e=>errors.push(String(e)));
  page.on("requestfailed",r=>errors.push(r.url()));
  page.on("console",m=>{if(m.type()==="error")errors.push(m.text())});
  await page.route(/^https?:/,route=>{errors.push(route.request().url());return route.abort()});
  await page.goto(url.href);
  async function decode(){
   await page.evaluate(async()=>{
    await document.fonts.ready;
    await Promise.all([...document.images].map(im=>im.decode()));
   });
  }
  let cases=0;
  for(const lang of ["en","ru"]){
   if(lang==="ru")await page.click("#lang");
   for(const pair of ["01","12","02","34"]){
    await page.click('[data-pair="'+pair+'"]');
    const views=await page.evaluate(p=>window.LP_READBACK.views[p==="34"?"food":"series"],pair);
    for(const view of views){
     await page.click('[data-view="'+view+'"]');
     await decode();
     const info=await page.evaluate(()=>{
      const $=id=>document.getElementById(id);
      const el=id=>$(id).getBoundingClientRect().toJSON();
      return {lang:document.documentElement.lang,links:[$("before").href,$("after").href],
        images:[$("left").src,$("right").src],same:JSON.stringify(el("left"))===JSON.stringify(el("right")),
        left:$("first").textContent,right:$("second").textContent,values:window.LP_READBACK.metrics,
        pose:document.querySelector("[data-view][aria-pressed=true]").dataset.view,
        pair:document.querySelector("[data-pair][aria-pressed=true]").dataset.pair};
     });
     assert.equal(info.lang,lang);
     assert.equal(info.pose,view);
     assert.equal(info.pair,pair);
     assert.ok(info.same);
     for(const href of info.links)assert.ok(fs.existsSync(fileURLToPath(href)));
     for(let j=0;j<2;j++){
      assert.equal(info.images[j],info.links[j]);
      assert.equal(path.basename(fileURLToPath(info.images[j])),states[pair[j]]+"-"+view+".png");
      const displayed=Number((j?info.right:info.left).replace("−","-").replace(",","."));
      assert.ok(Math.abs(displayed-info.values[states[pair[j]]])<.00051);
     }
     cases++;
    }
   }
   await page.click('[data-view="front"]');
   await page.click('[data-pair="01"]');
   await decode();
   for(const width of [1390,1024,775,641,390,320]){
    await page.setViewportSize({width,height:width>740?920:810});
    await page.evaluate(()=>window.scrollTo(0,0));
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth&&
     [...document.querySelectorAll("button,nav,footer,.reading")].every(e=>e.scrollWidth<=e.clientWidth+1)),
     "Overflow "+lang+" "+width);
    if(process.argv[3]&&[1390,390].includes(width))
     await page.screenshot({path:path.join(process.argv[3],"comparison-"+lang+"-"+width+".png")});
   }
   await page.setViewportSize({width:1390,height:920});
  }
  const range=page.locator("#divider");
  await range.press("Home");assert.equal(await range.inputValue(),"0");
  await range.press("End");assert.equal(await range.inputValue(),"100");
  await range.press("ArrowLeft");assert.equal(await range.inputValue(),"99");
  const box=await range.boundingBox();
  await page.mouse.move(box.x+box.width*.85,box.y+box.height*.34);
  await page.mouse.down();
  await page.mouse.move(box.x+box.width*.18,box.y+box.height*.47,{steps:8});
  await page.mouse.up();
  assert.equal(await range.inputValue(),"18");
  assert.equal(await page.locator("#stage").evaluate(e=>e.style.getPropertyValue("--split")),"18%");
  await page.goto(url.href+"?lang=en&view=angle&pair=12");
  await decode();
  assert.equal(await page.locator("#left").getAttribute("src"),"frames/trained-angle.png");
  if (fs.existsSync(path.join(folder, "Menu"))) {
   await page.click("#menu-link");
   for (const lang of ["en", "ru"]) {
    if (lang === "ru") await page.click("#lang");
    await page.waitForFunction(l => document.documentElement.lang === l, lang);
    assert.equal(await page.locator("nav a").count(), 10);
    for (let i = 0; i < 10; ++i) {
     await page.waitForFunction(n => Number(document.querySelector("#count").textContent) === n, i+1);
     await decode();
     const original = await page.evaluate(() => {
      const img = document.querySelector("img");
      return img.src === document.querySelector("#original").href && img.src === document.querySelector("#expand").href &&
             img.naturalWidth === 3360 && img.naturalHeight === 1890 && document.querySelector("#desc").textContent;
     });
     assert.ok(original);
     await page.keyboard.press("ArrowRight");
    }
    await page.waitForFunction(() => document.querySelector("#count").textContent === "01");
    for (const width of [1390,1024,775,641,390,320]) {
     await page.setViewportSize({width,height:880});
     assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), "Menu overflow "+lang+" "+width);
    }
   }
   await page.click("#home");
   await page.waitForURL(u => u.pathname === url.pathname && u.searchParams.get("lang") === "ru");
   await page.locator("#left[src^='frames/']").waitFor({timeout:5000});
   await decode();
   assert.equal(await page.locator("html").getAttribute("lang"), "ru");
   assert.equal(await page.locator("#left").getAttribute("src"),"frames/trained-angle.png");
   console.log("SkyUI viewer passed 10 originals per language, navigation and return to comparison");
  }
  assert.deepEqual(errors,[]);
  console.log("Game viewer passed",cases,"comparisons, 6 widths per language, keyboard, drag and direct link");
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
