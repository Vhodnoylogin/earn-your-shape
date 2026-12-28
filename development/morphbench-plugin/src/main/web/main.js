;(async function(){
  "use strict";
  const $=id=>document.getElementById(id),api=globalThis.LivingPhysiqueWorkbench,catalog=globalThis.LivingPhysiqueCatalog;
  const labels={arms:"Руки",shoulders:"Плечи",chest:"Грудь",core:"Корпус",back:"Спина",legs:"Ноги"};
  const activities={walk:"Ходьба",run:"Бег",sprint:"Спринт",swim:"Плавание",sneak:"Скрытность",melee:"Удары",powerAttack:"Силовые удары",archery:"Стрельба",block:"Блокирование",smithing:"Кузница (API)"};
  const unitsLabels={realSeconds:"реальных секунд",events:"событий",integrationEvents:"событий API"};
  const studio=globalThis.LivingPhysiqueStudio;
  const modelList=globalThis.LivingPhysiqueModels;
  const program=globalThis.LivingPhysiqueProgram;
  let models,scene,modelProfile;
  const scenarioApi=globalThis.LivingPhysiqueSequence;
  let simulation,calibration,pair,host,descriptor,editor,busy=false,measurement=null,actionGate=Promise.resolve(),releaseGate=null,validatedScenario=null,previewMode="calibration";
  let sequenceForm,sequenceDefinition=null,sequenceSimulation=null;
  function status(text,error=false){$("status").textContent=text;$("status").classList.toggle("error",error);}
  function option(select,value,text){const item=document.createElement("option");item.value=value;item.textContent=text;select.append(item);}
  function activityName(name){return Object.hasOwn(activities,name)?activities[name]:name;}
  function activityOptions(select,names,preferred,fallback){
    select.replaceChildren();
    for(const name of names)option(select,name,activityName(name));
    select.value=names.includes(preferred)?preferred:names.includes(fallback)?fallback:names[0]??"";
  }
  function activityRow(name){return descriptor.activityMatrix.rows.find(row=>row.activity===name);}
  function activityText(name,units){return activityName(name)+" · "+units+" "+(unitsLabels[activityRow(name)?.unit]||"единиц");}
  function renderForecast(){
    const row=activityRow($("activity").value);
    for(const item of $("activityMatrix").children)item.classList.toggle("selected",item.dataset.activity===row?.activity);
    LivingPhysiqueHistory.forecast(simulation,labels,activityText,row,descriptor.regionOrder,()=>({
      units:manualUnits(),survival:survivalSample()
    }));
  }
  function manualUnits(){
    const units=number("units",null,10000);
    if(activityRow($("activity").value)?.unit!=="realSeconds"&&!Number.isInteger(units)){
      throw new Error("Укажите целое число событий.");
    }
    return units;
  }
  function populate(){
    descriptor=simulation.describe();
    sequenceForm.setActivities(descriptor.activityMatrix.rows);
    $("profile").replaceChildren();
    for(const p of simulation.config.profiles){option($("profile"),p.id,p.id.toUpperCase()+(p.supported?"":" — нет морфов"));$("profile").lastChild.disabled=!p.supported;}
    $("profile").value=simulation.profile;
    if (modelProfile!==simulation.profile) {
      modelList.mount($("model"),models.entries,simulation.profile,scene);
      modelProfile=simulation.profile;
    }
    const names=Object.keys(simulation.config.settings.activities);
    activityOptions($("activity"),names,$("activity").value,"run");
    $("activity").dataset.previous=$("activity").value;
    restoreScenario(validatedScenario);
    editor.mount(simulation,descriptor,labels,activities,unitsLabels);
    $("exportProfile").replaceChildren();for(const p of simulation.config.profiles)option($("exportProfile"),p.id,p.id.toUpperCase());$("exportProfile").value=simulation.profile;
  }
  function render(){
    $("clock").textContent="Игровой день "+Number(simulation.result.day.toFixed(3)).toLocaleString("ru");
    const displayed=displaySimulation();
    $("scenarioActivity").dataset.previous=$("scenarioActivity").value;
    studio.results(displayed,previewMode,validatedScenario,descriptor,labels);
    studio.queueSummary(sequenceSimulation,sequenceDefinition);
    studio.pairState(pair,displayed);
    $("morphs").replaceChildren();
    for(const [name,value] of Object.entries(displayed.result.morphs)){
      const row=document.createElement("tr"),key=document.createElement("td"),number=document.createElement("td");
      key.textContent=name;number.textContent=value.toFixed(7);row.append(key,number);$("morphs").append(row);
    }
    if (previewMode==="actual") renderForecast();
    LivingPhysiqueHistory.render(displayed,labels,activityText,descriptor.regionOrder);
  }
  function invalidateMeasurement(){measurement=null;$("measurement").textContent="Форма изменилась: измерьте геометрию заново.";}
  function displaySimulation(){return previewMode==="calibration"?calibration:previewMode==="sequence"?sequenceSimulation:simulation;}
  function replaySequence(config,profile,definition=sequenceDefinition){
    return definition?scenarioApi.replay(simulation.kernel,config,profile,definition):null;
  }
  async function apply(isCurrent=()=>true,frame={}){
    const displayed=displaySimulation();
    pair.validateNames(displayed.describe().morphMatrix.rows.map(row=>row.name));
    const applied=await pair.apply(displayed.result.morphs,isCurrent);
    if(applied&&isCurrent())await pair.frame(frame);
    studio.pairState(pair,displaySimulation());
    if(!applied&&!pair.handles.length){
      $("previewStatus").textContent="Настройки изменились во время записи. Откройте обе модели заново.";
    }
  }
  async function sync(){render();invalidateMeasurement();if($("live").checked&&pair.handles.length===2)await apply();}
  function number(id,min,max) {
    const input=$(id);
    const value=input.valueAsNumber;
    const invalid=!Number.isFinite(value)||(min===null?value<=0:value<min)||value>max;
    if (invalid) {
      input.setAttribute("aria-invalid","true");
      const name=input.labels?.[0]?.textContent.trim()||"Количество";
      const range=min===null?"больше нуля и не больше "+max:"от "+min+" до "+max;
      throw new Error(name+". Введите число "+range+".");
    }
    input.removeAttribute("aria-invalid");
    return value;
  }
  function readScenario() {
    const days=number("scenarioDays",0,365),rest=number("scenarioRest",0,3650);
    const units=number("scenarioUnits",0,10000),food=number("scenarioFood",0,10000);
    const activity=$("scenarioActivity").value;
    if(!Number.isInteger(days))throw new Error("Введите целое число дней.");
    if(days>0&&units>0&&!activity)throw new Error("Выберите ежедневное действие.");
    if(descriptor&&activityRow(activity)?.unit!=="realSeconds"&&!Number.isInteger(units)){
      throw new Error("Укажите целое число событий в день.");
    }
    return program.normalize({activity,days,rest,units,food,survival:survivalSample()});
  }
  function survivalSample(){const mode=$("survivalSample").value;return {available:mode==="manual",enabled:mode!=="none",hunger:number("survivalHunger",0,1),wellFedThreshold:number("survivalThreshold",0,.999999)};}
  function restoreScenario(scenario){
    activityOptions($("scenarioActivity"),Object.keys(simulation.config.settings.activities),scenario.activity,"swim");
    $("scenarioActivity").prepend(new Option("Без тренировок",""));
    if(!scenario.activity && !scenario.units)$("scenarioActivity").value="";
    for(const [id,key] of [["scenarioDays","days"],["scenarioRest","rest"],["scenarioUnits","units"],["scenarioFood","food"]])$(id).value=scenario[key];
    const sample=scenario.survival;$("survivalSample").value=sample.enabled?(sample.available?"manual":"missing"):"none";$("survivalHunger").value=sample.hunger;$("survivalThreshold").value=sample.wellFedThreshold??.2;
  }
  function makeCalibration(config,scenario=readScenario(),profile=simulation.profile) {
    return program.replay(simulation.kernel,config,profile,scenario);
  }
  function importSimulation(data){
    if(!data||typeof data!=="object"||Array.isArray(data))throw new Error("Нужен объект JSON с настройками, профилем или отчётом.");
    if(Object.hasOwn(data,"rules")&&Object.hasOwn(data,"activities")){
      return simulation.reconfigured({...simulation.config,settings:data});
    }
    if(typeof data.id==="string"&&(Object.hasOwn(data,"morphs")||Object.hasOwn(data,"outputs"))){
      const profiles=simulation.config.profiles.slice(),index=profiles.findIndex(profile=>profile.id===data.id);
      if(index<0)profiles.push(data);else profiles[index]=data;
      return simulation.reconfigured({...simulation.config,profiles});
    }
    const candidate=new api.Simulation(simulation.kernel,simulation.config,simulation.profile);
    candidate.import(data);
    return candidate;
  }
  function importScenario(data,config){
    const names=Object.keys(config.settings.activities),activity=validatedScenario.activity;
    if(data.previewScenario)return program.normalize(data.previewScenario);
    if(names.includes(activity)||(!activity&&!validatedScenario.units))return validatedScenario;
    return {...validatedScenario,activity:names.includes("swim")?"swim":names[0]??"",days:names.length?validatedScenario.days:0};
  }
  async function prepareNative(filename,value){
    // Validate the complete configuration again before preparing native files.
    simulation.describe();const text=JSON.stringify(value,null,2);$("report").value=text;$("report").closest("details").open=true;
    if(!host.capabilities.includes("exports.prepare"))throw new Error("Хост не поддерживает сохранение файлов; скопируйте JSON ниже.");
    await MorphbenchAddon.request("exports.prepare",{filename,format:"json",text});
  }
  async function action(fn,message="Готово."){
    if (busy) return;
    busy=true;
    document.body.setAttribute("aria-busy","true");
    const controls=[...document.querySelectorAll("button:enabled,select:enabled,input:enabled")].filter(c=>!c.classList.contains("config-input")&&!c.closest("#configuration"));
    const focused=document.activeElement;
    for(const c of controls)c.disabled=true;
    status("Выполняется…");
    try{await editor.flush();actionGate=new Promise(resolve=>{releaseGate=resolve;});await fn();render();status(message);}catch(error){console.error(error);status(error.message,true);if(simulation)render();}
    finally{
      releaseGate?.();
      releaseGate=null;
      busy=false;
      for(const control of controls)control.disabled=false;
      document.body.removeAttribute("aria-busy");
      if(focused&&document.activeElement===document.body&&focused.isConnected)focused.focus({preventScroll:true});
    }
  }
  function bind(id,fn,message){
    $(id).addEventListener("click",async()=>{
      if(busy)return;
      await action(fn,message);
      if ($(id).closest("#files")) {
        const note=$("fileStatus");
        note.textContent=$("status").textContent;
        const pending=previewMode==="sequence"&&sequenceForm.modified;
        if (id==="export"&&(pending||!editor.valid)) {
          note.textContent="В отчёт вошёл последний проверенный расчёт. Изменения в форме ещё не применены.";
        }
      }
    });
  }
  try{
    const kernel=await api.Kernel.create(globalThis.LivingPhysiqueModule);
    activityOptions($("scenarioActivity"),Object.keys(catalog.settings.activities),"swim","swim");
    simulation=new api.Simulation(kernel,{settings:catalog.settings,profiles:catalog.profiles},"himbo");
    sequenceForm=new scenarioApi.SequenceForm($("sequenceRows"),$("sequenceStatus"),activityName,$("sequenceCycles"),()=>{
      status("");
      studio.nutritionFields(previewMode,validatedScenario.survival,displaySimulation().result.nutrition.source);
    });
    editor=new LivingPhysiqueEditor.ConfigEditor({simulation:()=>simulation,validate:async(config,isCurrent)=>{
      await actionGate;if(!isCurrent())return;
      const scenario=readScenario();
      const configChanged=JSON.stringify(config)!==JSON.stringify(simulation.config);
      const candidate=configChanged?simulation.reconfigured(config):simulation;
      const nextCalibration=makeCalibration(config,scenario);
      const sampleChanged=JSON.stringify(scenario.survival)!==JSON.stringify(validatedScenario.survival);
      const definition=sampleChanged&&sequenceDefinition?{...sequenceDefinition,survival:scenario.survival}:sequenceDefinition;
      const nextSequence=configChanged||sampleChanged?replaySequence(config,candidate.profile,definition):sequenceSimulation;
      const nextDisplayed=previewMode==="calibration"?nextCalibration:previewMode==="sequence"?nextSequence:candidate;
      if(pair?.handles.length===2)pair.validateNames(nextDisplayed.describe().morphMatrix.rows.map(row=>row.name));
      if(!isCurrent())return;
      simulation=candidate;
      calibration=nextCalibration;
      sequenceSimulation=nextSequence;
      sequenceDefinition=definition;
      validatedScenario=scenario;
      if(configChanged)descriptor=simulation.describe();
      render();
      invalidateMeasurement();
      if($("live").checked&&pair?.handles.length===2){try{await apply(isCurrent);}catch(error){error.configurationAccepted=true;throw error;}}
    }});
    validatedScenario=readScenario();calibration=makeCalibration(simulation.config,validatedScenario);
    host=await MorphbenchAddon.connect();
    const required=["models.list","previews.create","previews.close","previews.morphs.get","previews.morphs.set","previews.link","previews.view.get","previews.view.set","previews.geometry","previews.scene.get"];
    const missingMethods=required.filter(name=>!host.capabilities.includes(name));
    if(missingMethods.length)throw new Error("В Morphbench недоступны обязательные методы: "+missingMethods.join(", "));
    pair=new api.PreviewPair(MorphbenchAddon,host.capabilities);
    pair.onCameraError=error=>status("Не удалось связать камеры. Нажмите «Выровнять». "+error.message,true);
    models=await MorphbenchAddon.request("models.list");
    if(host.capabilities.includes("scene.get"))scene=await MorphbenchAddon.request("scene.get");
    populate();
    sequenceForm.replace([]);
    render();
    studio.init(mode=>{
      if (mode===previewMode)return;
      return action(async()=>{
        if(mode==="sequence"&&!sequenceSimulation){
          sequenceDefinition={steps:[],survival:survivalSample()};
          sequenceSimulation=replaySequence(simulation.config,simulation.profile);
        }
        previewMode=mode;
        await sync();
      },"Сценарий выбран.");
    },schedule);
    $("source").textContent="C++ / WASM: "+(catalog.source?.revision||catalog.source?.commit||"локальные исходники")+". Матрицы, предварительная нагрузка и изменения состояния получены от того же C++-ядра, что используется модом.";
    $("activity").addEventListener("change",()=>{
      switchUnits($("activity").value,$("activity").dataset.previous,$("units"));
      $("activity").dataset.previous=$("activity").value;
      renderForecast();
    });
    $("units").addEventListener("input",()=>{if(!busy)renderForecast();});
    $("profile").addEventListener("change",()=>action(async()=>{const selected=$("profile").value;await pair.close();simulation.setProfile(selected);calibration=makeCalibration(simulation.config,validatedScenario);sequenceSimulation=replaySequence(simulation.config,selected);populate();await sync();},"Профиль выбран. Откройте подходящую модель."));
    $("model").addEventListener("change",()=>action(async()=>{invalidateMeasurement();await pair.close();render();},"Модель выбрана. Откройте пару для сравнения."));
    bind("open",async()=>{
      invalidateMeasurement();
      if(!$("model").value)throw new Error("Выберите модель из каталога.");
      await pair.open($("model").value,descriptor.morphMatrix.rows.map(row=>row.name));
      await apply(undefined,{yaw:0,pitch:0,zoom:1.55,pan:[0,0]});
    },"Пара открыта. Слева исходная форма, справа результат.");
    bind("close",async()=>{invalidateMeasurement();await pair.close();render();},"Модели закрыты.");
    $("live").addEventListener("change",()=>{
      if($("live").checked&&pair.handles.length===2)action(async()=>{await apply();invalidateMeasurement();});
    });
    bind("apply",async()=>{await apply();invalidateMeasurement();},"Форма применена в масштабе исходного тела.");
    for(const [id,yaw] of [["front",0],["side",90],["back",180]])bind(id,()=>pair.frame({yaw,pitch:0,zoom:1.55,pan:[0,0]}),"Ракурс и масштаб обеих моделей выровнены.");
    bind("torso",()=>pair.frame({zoom:2,pan:[0,-24]}),"Корпус показан крупно в одинаковом масштабе.");
    bind("align",()=>pair.frame(),"Масштаб и положение выровнены по исходному телу.");
    function addStep(step) {
      const row=sequenceForm.append(step);
      sequenceForm.dirty();
      row.querySelector("[data-action]").focus();
    }
    $("sequenceAdd").addEventListener("click",()=>addStep());
    $("sequenceWait").addEventListener("click",()=>addStep({kind:"wait",quantity:1440}));
    $("sequenceFood").addEventListener("click",()=>addStep({kind:"food",quantity:1}));
    $("sequenceExample").addEventListener("click",()=>{
      for(const step of scenarioApi.example)sequenceForm.append(step);
      sequenceForm.dirty();
    });
    async function calculateSequence(definition) {
      const candidate=replaySequence(simulation.config,simulation.profile,definition);
      sequenceDefinition=definition;
      sequenceSimulation=candidate;
      previewMode="sequence";
      sequenceForm.modified=false;
      $("sequenceStatus").textContent="";
      await sync();
    }
    bind("sequenceClear",async()=>{
      sequenceForm.replace([]);
      await calculateSequence(sequenceForm.definition(survivalSample()));
    },"Очередь очищена.");
    bind("sequenceRun",async()=>{
      try {
        await calculateSequence(sequenceForm.definition(survivalSample()));
      } catch(error) {
        $("sequenceStatus").classList.add("error");
        $("sequenceStatus").textContent=error.message;
        throw error;
      }
    },"Очередь рассчитана от исходной формы.");
    bind("train",async()=>{simulation.act("activity",{day:simulation.result.day,activity:$("activity").value,units:manualUnits(),survival:survivalSample()});previewMode="actual";await sync();},"Действие учтено. Дневной лимит применяется отдельно к каждой области.");
    bind("nextDay",async()=>{simulation.act("advance",{day:simulation.result.day+1,survival:survivalSample()});previewMode="actual";await sync();},"Прошёл один игровой день.");
    bind("advanceHours",async()=>{simulation.act("advance",{day:simulation.result.day+number("hours",0,87600)/24,survival:survivalSample()});previewMode="actual";await sync();},"Игровые часы переведены вперёд. Нагрузка не добавлена.");
    bind("rest",async()=>{simulation.act("advance",{day:simulation.result.day+number("restDays",0,3650),survival:survivalSample()});previewMode="actual";await sync();},"Время бездействия учтено, включая период сохранения формы.");
    bind("repeat",async()=>{
      const days=number("trainingDays",1,365),units=manualUnits(),activity=$("activity").value,survival=survivalSample();
      if(!Number.isInteger(days))throw new Error("Введите целое число дней.");
      if(simulation.scenario.steps.length+days>2048)throw new Error("Сценарий превысит 2048 шагов. Начните заново или сохраните отчёт.");
      const candidate=simulation.reconfigured(simulation.config);
      for(let i=0;i<days;i++){
        candidate.act("activity",{day:candidate.result.day+1,activity,units,survival});
        if(i%10===0){status("Тренировка: день "+(i+1)+" из "+days);await new Promise(resolve=>requestAnimationFrame(resolve));}
      }
      simulation=candidate;previewMode="actual";
      await sync();
    },"Ежедневные действия рассчитаны. На каждом дне выполнен один пакет выбранной активности.");
    bind("reset",async()=>{simulation.act("initial",{day:0,survival:survivalSample()});previewMode="actual";await sync();},"Исходная форма восстановлена.");
    bind("roundtrip",async()=>{const before=simulation.result.state.slice();const result=simulation.call("decode");if(JSON.stringify(before)!==JSON.stringify(result.state))throw new Error("Байты состояния изменились после загрузки.");},"Сохранение и загрузка: байты состояния совпадают.");
    bind("geometry",async()=>{
      if(!host.capabilities.includes("previews.geometry"))throw new Error("Хост не предоставляет геометрию независимой модели.");
      if(JSON.stringify(pair.applied)!==JSON.stringify(displaySimulation().result.morphs))throw new Error("Сначала примените показанную форму к модели, затем измерьте геометрию.");
      measurement=await pair.measure();measurement.previewMode=previewMode;measurement.previewState=displaySimulation().result.state.slice();
      const changed=measurement.shapes.reduce((s,x)=>s+x.changed,0),total=measurement.shapes.reduce((s,x)=>s+x.vertices,0),max=Math.max(0,...measurement.shapes.map(x=>x.maxDisplacement));
      $("measurement").textContent="Изменено вершин: "+changed+" / "+total+". Максимальное смещение: "+max.toFixed(6)+" игровых единиц. Дельты TRI квантованы хостом.";
    },"Геометрия измерена через публичный API Morphbench.");
    bind("export",async()=>{
      const snapshot=simulation.snapshot(catalog.source);
      snapshot.geometry=measurement?.epoch===pair.epoch&&measurement.resource===pair.resource&&JSON.stringify(measurement.previewState)===JSON.stringify(displaySimulation().result.state)?measurement:null;
      snapshot.previewMode=previewMode;snapshot.previewScenario=JSON.parse(JSON.stringify(validatedScenario));snapshot.previewResult=JSON.parse(JSON.stringify(displaySimulation().result));
      snapshot.interactionSequence=sequenceDefinition;
      snapshot.interactionReplay=sequenceSimulation?.scenario??null;
      snapshot.model=pair.resource;snapshot.selectedModel=$("model").value;snapshot.previewApplied=pair.applied;
      const text=JSON.stringify(snapshot,null,2);$("report").value=text;
      if(host.capabilities.includes("exports.prepare"))await MorphbenchAddon.request("exports.prepare",{filename:"EarnYourShape-workbench.json",format:"json",text});
      $("report").closest("details").open=true;
    },"Отчёт подготовлен. Можно сохранить файл через Morphbench или скопировать текст.");
    $("importFile").addEventListener("change",()=>action(async()=>{
      const file=$("importFile").files[0];if(!file)return;$("importFile").value="";
      if(file.size>4194304)throw new Error("Файл превышает 4 МиБ. Лимит конфигурации C++ — 1 МиБ.");
      const data=JSON.parse(await file.text());
      // Validate candidate before closing the current preview or replacing state.
      const candidate=importSimulation(data),nextScenario=importScenario(data,candidate.config);
      const nextCalibration=makeCalibration(candidate.config,nextScenario,candidate.profile);
      const keepSequence=!data.state&&!data.config&&(Object.hasOwn(data,"rules")||typeof data.id==="string");
      const nextDefinition=keepSequence?sequenceDefinition:data.interactionSequence??null;
      const nextSequence=replaySequence(candidate.config,candidate.profile,nextDefinition);
      if(data.previewMode==="sequence"&&!nextSequence)throw new Error("В отчёте нет показанной последовательности.");
      if(pair.handles.length===2&&candidate.profile===simulation.profile){
        pair.validateNames(candidate.describe().morphMatrix.rows.map(row=>row.name));
      }else if(pair.handles.length){
        await pair.close();
      }
      simulation=candidate;calibration=nextCalibration;validatedScenario=nextScenario;sequenceDefinition=nextDefinition;sequenceSimulation=nextSequence;
      if(data.previewMode==="calibration"||data.previewMode==="actual"||data.previewMode==="sequence")previewMode=data.previewMode;
      else if(data.state)previewMode="actual";
      else if(previewMode==="sequence"&&!sequenceSimulation)previewMode="calibration";
      populate();
      if(!keepSequence)sequenceForm.replace(sequenceDefinition?.steps??[],sequenceDefinition?.cycles??1);
      await sync();
    },"JSON проверен C++-ядром и загружен."));
    function schedule(){
      if(busy)return;
      status("");
      studio.nutritionFields(previewMode,validatedScenario.survival,displaySimulation().result.nutrition.source);
      editor.schedule();
    }
    $("nutritionMode").addEventListener("change",schedule);
    function switchUnits(current,prior,field){
      const unit=activityRow(current)?.unit;
      const previous=activityRow(prior)?.unit;
      if(!current)field.value="0";
      else if(!previous || (unit!==previous && field.valueAsNumber>0)){
        field.value=unit==="realSeconds"?"600":"10";
      }
    }
    $("scenarioActivity").addEventListener("input",()=>{
      switchUnits($("scenarioActivity").value,$("scenarioActivity").dataset.previous,$("scenarioUnits"));
      $("scenarioActivity").dataset.previous=$("scenarioActivity").value;
      schedule();
    });
    for(const id of ["scenarioUnits","scenarioDays","scenarioRest","scenarioFood","survivalSample","survivalHunger","survivalThreshold"]){
      $(id).addEventListener("input",schedule);
    }
    bind("feed",async()=>{simulation.act("feed",{day:simulation.result.day,portions:number("foodUnits",null,10000),survival:survivalSample()});previewMode="actual";await sync();},"Порции питания учтены C++-ядром.");
    bind("exportSettings",()=>prepareNative("settings.json",simulation.config.settings),"Подготовлен settings.json. Сохраните его в SKSE/Plugins/LivingPhysique/.");
    bind("exportBodyProfile",()=>{const profile=simulation.config.profiles.find(p=>p.id===$("exportProfile").value);return prepareNative(profile.id+".json",profile);},"Профиль подготовлен. Сохраните его в SKSE/Plugins/LivingPhysique/profiles/.");
    bind("exportConfig",()=>prepareNative("EarnYourShape-configuration.json",simulation.config),"Конфигурация стенда подготовлена. Для мода используйте отдельные settings.json и файлы профилей.");
    document.body.classList.remove("loading");
    document.body.removeAttribute("aria-busy");
    status("C++ → WebAssembly готово. Выберите профиль и модель.");
  }catch(error){
    console.error(error);
    document.body.classList.remove("loading");
    document.body.removeAttribute("aria-busy");
    $("pairState").textContent="Ошибка загрузки";
    status(error.message,true);
    for(const c of document.querySelectorAll("button,select,input"))c.disabled=true;
  }
})();
