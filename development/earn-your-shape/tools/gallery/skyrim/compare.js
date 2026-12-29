"use strict";
const $=id=>document.getElementById(id);
const params=new URLSearchParams(location.search);
const data=window.LP_READBACK;
const views={front:["Front","Спереди"],angle:["Three-quarter","Три четверти"],
  side:["Side","Сбоку"],back:["Back","Со спины"],full:["Full length","В полный рост"]};
const pairs={"01":["Training","Тренировка"],"12":["Rest","Отдых"],"02":["90 days","90 дней"],"34":["Surplus","Переедание"]};
const states=["neutral","trained","rested","balanced","surplus"];
const names=[["Day 0","День 0"],["Day 30","День 30"],["Day 90","День 90"],["Before","До еды"],["After","После еды"]];
let ru=params.get("lang")==="ru";
let pair=Object.hasOwn(pairs,params.get("pair"))?params.get("pair"):"01";
let view=params.get("view");
const t=(en,ruText)=>ru?ruText:en;
const text=(id,value)=>{$(id).textContent=value};
const label=i=>t(...names[i]);

function divider(){
 const n=Number($("divider").value);
 $("stage").style.setProperty("--split",n+"%");
 $("stage").toggleAttribute("data-edge",n===0||n===100);
 $("divider").setAttribute("aria-valuetext",label(pair[0])+" "+n+"%, "+label(pair[1])+" "+(100-n)+"%");
}

function setViews(){
 const options=data.views[pair==="34"?"food":"series"];
 if(!options.includes(view))view=options[0];
 const group=document.querySelector('[aria-labelledby="camera"]');
 if(group.dataset.views!==options.join()){
   group.replaceChildren();
   for(const v of options){
     const b=document.createElement("button");
     b.type="button";
     b.dataset.view=v;
     b.addEventListener("click",()=>{view=v; render()});
     group.append(b);
   }
   group.dataset.views=options.join();
 }
 group.querySelectorAll("button").forEach(b=>{
   b.textContent=t(...views[b.dataset.view]);
   b.setAttribute("aria-pressed",String(b.dataset.view===view));
 });
}

function showFrame(i,j){
 const img=$(j?"right":"left"),link=$(j?"after":"before");
 const file="frames/"+states[i]+"-"+view+".png";
 if(img.getAttribute("src")!==file)img.src=file;
 img.alt=label(i)+", "+t(...views[view]);
 link.href=file;
 link.textContent=label(i)+t(" · original"," · оригинал");
 text(j?"to":"from",label(i));
 const n=data.metrics[states[i]],b=$(j?"second":"first");
 const bar=b.previousElementSibling.firstElementChild;
 bar.style.width=(Math.abs(n)*50)+"%";
 bar.classList.toggle("negative",n<0);
 b.textContent=(n>0?"+":n<0?"−":"")+Math.abs(n).toFixed(3).replace(".",ru?",":".");
}

function render(){
 const food=pair==="34";
 document.documentElement.lang=ru?"ru":"en";
 text("lang",ru?"English":"Русский");
 text("kind",t("Skyrim SE · In game","Skyrim SE · В игре"));
 text("title",food?t("Muscle under fat","Мышцы под жиром"):t("90 days in Skyrim","90 дней в Скайриме"));
 text("description",food?t(
   "The same trained character eats 42 apples in a scripted test to fill the reserve. Notice the waist and abdomen. The forearm muscle key stays above 0.99.",
   "После тренировки персонаж в тесте съедает 42 яблока, пополняя запас до предела. Сравните талию и живот. Морф предплечья остаётся выше 0,99."):
   t("For 30 days a script reported ten minutes of swimming per day. Then the character rested for 60 days. The calendar ran faster with nutrition off.",
     "30 дней скрипт передавал моду нагрузку от десяти минут плавания в день. Затем персонаж отдыхал 60 дней. Время шло быстрее, питание было выключено."));
 text("compare",t("Compare","Сравнение"));
 text("camera",t("Camera","Ракурс"));
 text("tip",t("Drag the divider or use the arrow keys. Home and End reveal each original.",
   "Потяните за линию или нажимайте стрелки. Home и End покажут кадры целиком."));
 const morph=food?"TorsoBellyChub":"ArmsFore";
 text("variable","RaceMenu · "+morph);
 text("explain",t("These are Earn Your Shape’s morph values. Zero is the starting shape. Body weight and camera stayed fixed. Idle animations continued.",
   "Здесь показан вклад мода в морф. Ноль соответствует исходной форме. Вес и камера не менялись. Анимация покоя продолжала работать."));
 text("runtime","SE 1.7.104  ·  "+t("Weight ","Вес ")+data.weight);
 $("divider").setAttribute("aria-label",t("Reveal the earlier image","Доля раннего кадра"));
 document.querySelectorAll("[data-pair]").forEach(b=>{
   b.textContent=t(...pairs[b.dataset.pair]);
   b.setAttribute("aria-pressed",String(b.dataset.pair===pair));
 });
 setViews();
 if ($("menu-link")) {
   text("menu-link", t("SkyUI screenshots →", "Меню SkyUI →"));
   $("menu-link").href = "Menu/index.html?" + new URLSearchParams({lang:ru?"ru":"en", pair, view});
 }
 [...pair].forEach(showFrame);
 divider();
}
$("lang").addEventListener("click",()=>{ru=!ru;render()});
document.querySelectorAll("[data-pair]").forEach(b=>b.addEventListener("click",()=>{pair=b.dataset.pair;render()}));
const input=$("divider");
input.addEventListener("input",divider);
// Align pointer coordinates to the full width, independent of the native range thumb.
function position(e){
 const box=input.getBoundingClientRect();
 input.value=String(Math.round(100*(e.clientX-box.left)/box.width));
 divider();
}
input.addEventListener("pointerdown",e=>{
 if(!e.isPrimary || e.button!==0)return;
 e.preventDefault();
 input.focus({preventScroll:true});input.setPointerCapture(e.pointerId);position(e);
});
input.addEventListener("pointermove",e=>{if(input.hasPointerCapture(e.pointerId))position(e)});
input.addEventListener("pointerup",e=>{
 if(input.hasPointerCapture(e.pointerId)){position(e);input.releasePointerCapture(e.pointerId)}
});
render();
