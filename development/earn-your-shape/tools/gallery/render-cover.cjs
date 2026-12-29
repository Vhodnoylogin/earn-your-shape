"use strict";
// Photograph the local title page. Its image elements use the verified game frames as supplied.
const fs=require("node:fs"),path=require("node:path"),assert=require("node:assert/strict");
const {pathToFileURL}=require("node:url");
const {chromium}=require(process.env.LP_PLAYWRIGHT||"playwright");
const [gallery,output,view="angle"]=process.argv.slice(2);
assert.ok(gallery&&output&&["front","angle","side","full"].includes(view));
const href=name=>pathToFileURL(path.resolve(gallery,"frames",name+"-"+view+".png")).href;

(async()=>{
  const browser=await chromium.launch({headless:true,executablePath:process.env.LP_CHROME});
  try {
    const page=await browser.newPage({deviceScaleFactor:1});
    const errors=[];
    page.on("pageerror",e=>errors.push(e.message));
    page.on("requestfailed",r=>errors.push(r.url()));
    await page.route(/^https?:/,route=>route.abort());
    await page.goto(pathToFileURL(path.join(__dirname,"cover","index.html")).href);
    await page.evaluate(async urls=>{
      await document.fonts.ready;
      await Promise.all(Array.from(document.images,async (im,i)=>{
        im.src=urls[i];
        await im.decode();
      }));
    },[href("neutral"),href("trained")]);
    for(const [name,width,height] of [["Earn-Your-Shape",1920,1080],["Header",1300,372]]){
      const file=path.join(output,name+".png");
      assert.ok(!fs.existsSync(file),"Choose an empty destination");
      await page.setViewportSize({width,height});
      assert.ok(await page.evaluate(()=>document.querySelector("h1").getClientRects().length>0 &&
        document.querySelector("h1").scrollWidth<=document.querySelector(".copy").clientWidth &&
        [...document.images].every(im=>im.complete && im.naturalWidth*5===im.naturalHeight*4)));
      const png=await page.screenshot({path:file,animations:"disabled"});
      assert.equal(png.readUInt32BE(16),width);
      assert.equal(png.readUInt32BE(20),height);
      assert.ok(png.length<8000000);
      console.log(name,width,height,png.length);
    }
    assert.deepEqual(errors,[]);
  } finally {await browser.close()}
})().catch(error=>{console.error(error);process.exitCode=1});
