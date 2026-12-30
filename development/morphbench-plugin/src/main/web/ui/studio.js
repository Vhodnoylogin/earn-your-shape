/* Small DOM helpers for the two tabs. Values use the game's units. */
;(function (global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const labels = {arms:"Руки", shoulders:"Плечи", chest:"Грудь", core:"Корпус", back:"Спина", legs:"Ноги"};
  const activities = {walk:"Ходьба", run:"Бег", sprint:"Спринт", swim:"Плавание", sneak:"Скрытность",
    melee:"Попадания", powerAttack:"Силовые удары", archery:"Стрельба", block:"Блокирование", smithing:"Кузница (API)"};
  const units = {realSeconds:"с", events:"события", integrationEvents:"события API"};
  const fmt = value => Number(value.toFixed(3)).toLocaleString("ru", {maximumFractionDigits: 3});
  const signed = value => (value >= 0 ? "+" : "−") + Math.abs(value).toFixed(4).replace(".", ",");
  const activityName = name => Object.hasOwn(activities, name) ? activities[name] : name;

  function selectTab(id) {
    for (const tab of document.querySelectorAll('[role="tab"]')) {
      const target = tab.getAttribute("aria-controls");
      const active = target === id;
      tab.tabIndex = active ? 0 : -1;
      tab.setAttribute("aria-selected", String(active));
      $(target).hidden = !active;
    }
    $("repeatField").hidden = id !== "simulation";
    $("matrixProfile").hidden = id !== "matrix";
  }

  function init() {
    const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
    for (const tab of tabs) {
      tab.addEventListener("click", () => selectTab(tab.getAttribute("aria-controls")));
      tab.addEventListener("keydown", event => {
        if (!["ArrowLeft", "ArrowRight", "Home", "End"].includes(event.key)) return;
        event.preventDefault();
        const next = event.key === "Home" ? tabs[0] : event.key === "End" ? tabs.at(-1) : tabs.find(other => other !== tab);
        next.click();
        next.focus();
      });
    }
  }

  function pairState(pair, sim) {
    const ready = pair.handles.length === 2 && Boolean(pair.resource);
    const aligned = ready && JSON.stringify(pair.applied) === JSON.stringify(sim.result.morphs);
    $("pairState").textContent = aligned ? "До  /  После" : "Нет сравнения";
    $("pairState").classList.toggle("stale", !aligned);
    $("pairTools").hidden = !ready;
    $("open").hidden = Boolean(pair.handles.length);
    $("close").hidden = !pair.handles.length;
    $("model").title = $("model").value || "Выберите модель из каталога MorphBench";
    $("previewStatus").textContent = ready && !aligned ? "Откройте пару заново для сравнения." :
      !ready && !$("model").value ? "Выберите модель с TRI. Матрицу можно редактировать без модели." : "";
  }

  function survival() {
    const choice = $("survivalSample").value;
    const manual = choice === "manual" && !$("survivalFields").hidden;
    const read = (id, max) => {
      const x = $(id).valueAsNumber;
      if (!Number.isFinite(x) || x < 0 || x > max) throw new Error("Проверьте голод и порог Survival.");
      return x;
    };
    return {available: manual, enabled: !$("survivalFields").hidden && choice !== "none",
      hunger: manual ? read("survivalHunger", 1) : 0, wellFedThreshold: manual ? read("survivalThreshold", .999999) : .2};
  }

  function sampleFields(sample) {
    if (!sample) return;
    $("survivalSample").value = sample.enabled ? sample.available ? "manual" : "missing" : "none";
    $("survivalHunger").value = String(sample.hunger ?? .1);
    $("survivalThreshold").value = String(sample.wellFedThreshold ?? .2);
  }

  function hints() {
    const mode = $("nutritionMode").value;
    const usesSurvival = mode === "survival" || mode === "auto";
    const selected = $("survivalSample").value;
    $("survivalFields").hidden = !usesSurvival;
    $("survivalValues").hidden = selected !== "manual";
    const unavailable = usesSurvival && selected !== "manual" && !(mode === "auto" && selected === "none");
    $("survivalHelp").textContent = unavailable ? "Без данных Survival запас питания заморожен."
      : selected === "none" ? "Survival выключен. Используется обычный расход порций."
      : $("survivalHunger").valueAsNumber < $("survivalThreshold").valueAsNumber
        ? "Голод ниже порога. Еда пополняет запас. Образец постоянный."
        : "Голод на пороге или выше. Еда не пополняет запас.";
    const rows = Array.from($("sequenceRows").querySelectorAll("select"), select => select.value);
    $("sequenceFoodNote").textContent = rows.includes("food") && mode === "off"
      ? "Еда не меняет форму в режиме «Только мышцы»." : "";
    $("sequenceHint").textContent = rows.length === 0 ? ""
      : rows.some(key => key.startsWith("travel/"))
        ? "Бездействие в пути — " + $("travelInactivityPercent").value + "%. Пешком учитывается ходьба, верхом нагрузки нет."
      : !rows.some(key => key.startsWith("wait")) && $("sequenceCycles").valueAsNumber > 1
        ? "Без пауз все повторы попадут в один игровой день."
        : "Движение задаётся в реальных секундах. Паузы и быстрое перемещение двигают игровые часы.";
  }

  function meter(name, value, note) {
    const row = document.createElement("div");
    row.className = "region";
    row.title = note;
    const title = document.createElement("span");
    title.textContent = name;
    const track = document.createElement("div");
    track.className = "track";
    const fill = document.createElement("span");
    const tone = value < 0 ? "negative" : "positive";
    fill.className = "bar " + tone;
    fill.style.left = Math.min(50, (1 + value) * 50) + "%";
    fill.style.width = Math.abs(value) * 50 + "%";
    track.append(fill);
    const score = document.createElement("strong");
    score.textContent = value === 0 ? "0" : signed(value);
    if (value !== 0) score.className = tone;
    row.append(title, track, score);
    return row;
  }

  function results(simulation, descriptor, modified) {
    const result = simulation.result;
    $("results").hidden = !simulation.scenario.steps.length && simulation.scenario.origin.op === "initial";
    $("resultTitle").textContent = (modified ? "Прошлый результат" : "Результат") + " · день " + fmt(result.day);
    if ($("results").hidden) return;
    const regions = descriptor.regionOrder.map(key => {
      const region = result.regions[key];
      const note = "Нагрузка за сутки " + fmt(region.dailyLoad) + " · последняя активность в день " + fmt(region.lastActiveDay);
      return meter(labels[key] || key, region.condition, note);
    });
    const source = result.nutrition?.source || "off";
    $("nutritionState").textContent = "";
    if (source !== "off") {
      const reserve = result.nutrition.reserve;
      regions.push(meter("Запас", reserve, "Запас питания от −1 до +1"));
      $("nutritionState").textContent = source === "unavailable" ? "Нет данных Survival. Запас заморожен."
        : reserve > 0 ? "Избыток питания увеличивает жировую прослойку."
        : reserve < 0 ? "Дефицит питания уменьшает объём тела." : "Запас на исходном уровне.";
    }
    $("regions").replaceChildren(...regions);
    $("morphs").replaceChildren(...Object.entries(result.morphs).map(([name, value]) => {
      const row = document.createElement("tr");
      row.insertCell().textContent = name;
      row.insertCell().textContent = value.toFixed(7);
      return row;
    }));
    const caption = (name, count) => {
      const rule = descriptor.activityMatrix.rows.find(row => row.activity === name);
      return activityName(name) + " · " + count + " " + (units[rule?.unit] || "ед.");
    };
    global.LivingPhysiqueHistory.render(simulation, labels, caption, descriptor.regionOrder);
  }
  global.LivingPhysiqueStudio = {init, selectTab, hints, survival, sampleFields, pairState, results, fmt,
    labels, units, activities, activityName};
})(globalThis);
