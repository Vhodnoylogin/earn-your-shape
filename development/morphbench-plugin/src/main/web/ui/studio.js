/* Presentation for MorphBench. Inputs and output values stay in game units. */
;(function (global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const tabs = {calibration: "trainingTab", sequence: "sequenceTab", actual: "manualTab"};
  const plans = {
    swimPlan: {units: 600, mode: "off"},
    feastPlan: {units: 600, mode: "standalone"},
    idlePlan: {units: 0, mode: "standalone"}
  };
  const fmt = value => Number(value.toFixed(4)).toLocaleString("ru", {maximumFractionDigits: 4});
  const signed = value => (value >= 0 ? "+" : "−") + Math.abs(value).toFixed(4).replace(".", ",");

  function init(selectTab, draft) {
    const keys = Object.keys(tabs);
    for (const [mode, id] of Object.entries(tabs)) {
      const tab = $(id);
      tab.addEventListener("click", () => selectTab(mode));
      tab.addEventListener("keydown", async event => {
        if (!["ArrowLeft", "ArrowRight", "Home", "End"].includes(event.key)) return;
        event.preventDefault();
        const offset = event.key === "ArrowRight" ? 1 : -1;
        const next = event.key === "Home" ? keys[0] : event.key === "End" ? keys.at(-1)
          : keys[(keys.indexOf(mode) + offset + keys.length) % keys.length];
        await selectTab(next);
        document.querySelector("[role=tab][aria-selected=true]").focus();
      });
    }
    $("daySlider").addEventListener("input", () => {
      $("scenarioDays").value = $("daySlider").value;
      draft();
    });
    $("scenarioDays").addEventListener("input", () => {
      if ($("scenarioDays").value) $("daySlider").value = $("scenarioDays").value;
    });
    for (const [id, plan] of Object.entries(plans)) {
      $(id).addEventListener("click", () => {
        $("scenarioActivity").value = plan.units ? "swim" : "";
        $("scenarioDays").value = $("daySlider").value = "30";
        $("scenarioRest").value = "0";
        $("scenarioUnits").value = String(plan.units);
        $("nutritionMode").value = plan.mode;
        if (plan.mode !== "off") $("scenarioFood").value = "5";
        draft();
      });
    }
  }

  function selected(mode) {
    for (const [key, id] of Object.entries(tabs)) {
      const tab = $(id);
      tab.tabIndex = key === mode ? 0 : -1;
      tab.setAttribute("aria-selected", String(key === mode));
      $(tab.getAttribute("aria-controls")).hidden = key !== mode;
    }
  }

  function pairState(pair, sim) {
    const ready = pair.handles.length === 2 && Boolean(pair.resource);
    const aligned = ready && JSON.stringify(pair.applied) === JSON.stringify(sim.result.morphs);
    const hasSelection = Boolean($("model").value);
    const state = $("pairState");
    state.textContent = !ready ? "Без пары" : aligned ? "Пара открыта" : "Не применено";
    state.classList.toggle("ready", aligned);
    state.classList.toggle("stale", ready && !aligned);
    $("pairTools").hidden = !ready && !pair.handles.length;
    $("open").hidden = ready;
    $("model").title = $("model").value;
    $("pairCaption").textContent = !aligned ? "Старая форма" : "Результат";
    $("previewStatus").textContent = !ready
      ? (hasSelection ? "" : "Выберите файл тела с TRI. Морфы проверяются при открытии.")
      : aligned ? "" : "Расчёт изменился. Нажмите «Применить», чтобы обновить правую модель.";
  }

  function nutritionFields(mode, sample, active) {
    const source = $("nutritionMode").value;
    const usesSurvival = source === "survival" || source === "auto";
    const manual = $("survivalSample").value === "manual";
    $("survivalFields").hidden = !usesSurvival;
    $("survivalValues").hidden = !manual;
    $("foodField").hidden = mode !== "calibration" || source === "off";
    $("manualMeal").hidden = source === "off";
    if (usesSurvival) {
      $("survivalHelp").textContent = !manual
        ? (source === "auto" && $("survivalSample").value === "none"
          ? "Survival выключен. Используется обычный расход порций."
          : "Нет данных Survival. Запас не меняется. Для примера задайте голод вручную.")
        : (sample.hunger < sample.wellFedThreshold
          ? "Голод ниже порога. Еда пополняет запас."
          : "Голод на пороге или выше. Еда не пополняет запас.") +
          " Образец постоянный, без связи с игрой.";
    }
    const withFood = Boolean($("sequenceRows").querySelector('[data-action] option[value="food"]:checked'));
    const note = $("sequenceFoodNote");
    note.hidden = !withFood || (active !== "off" && active !== "unavailable");
    note.textContent = active === "off" ? "Еда не повлияет на тело. Выберите «Мышцы и жир» для учёта порций."
      : "Без данных Survival еда не меняет запас.";
  }

  function renderPlan(descriptor, plan, labels, source) {
    const action = descriptor.activityMatrix.rows.find(row => row.activity === plan.activity);
    $("dailyAmount").hidden = !plan.activity;
    const seconds = action?.unit === "realSeconds";
    const apiOnly = action?.unit === "integrationEvents";
    $("scenarioUnitLabel").textContent = seconds ? "Реальных секунд в день" : apiOnly ? "Событий API" : "Событий в день";
    $("scenarioUnits").step = seconds ? "any" : "1";
    $("daySlider").value = plan.days;
    const targets = descriptor.regionOrder.filter((key, i) => action?.perUnit[i] > 0).map(key => labels[key].toLowerCase());
    const amount = seconds && plan.units >= 60 ? fmt(plan.units / 60) + " мин в день · " : "";
    const actionName = !seconds && !apiOnly ? ({melee: "Попадания", powerAttack: "Силовые попадания",
      archery: "Попадания из лука или арбалета", block: "Успешные блоки"})[plan.activity] : null;
    const api = apiOnly ? "Только через API. " : "";
    $("doseNote").textContent = plan.units && plan.days ? api + amount + (actionName ? actionName + " · " : "") + targets.join(", ")
      : !plan.days ? "Курс пропущен. Учтена только пауза после него." : "Без тренировок. Учитываются время и выбранный режим питания.";
    const basal = descriptor.nutrition.basalPerDay;
    const cost = plan.units * (action?.energyPerUnit || 0);
    $("dailyCosts").textContent = !plan.days ? "" : source === "standalone"
      ? "Расход за сутки " + fmt(basal + cost) + " порц. (основа " + fmt(basal) + " + нагрузка " + fmt(cost) + "). Еда " + fmt(plan.food) + " порц."
      : source === "survival" ? "Расход на нагрузку " + fmt(cost) + " порц. Голод задаёт Survival." : "";
    for (const [id, recipe] of Object.entries(plans)) {
      const supports = !recipe.units || descriptor.activityMatrix.rows.some(row => row.activity === "swim");
      $(id).hidden = !supports;
      const matches = plan.days === 30 && plan.rest === 0 && plan.units === recipe.units &&
        (!recipe.units || plan.activity === "swim") && recipe.mode === descriptor.nutrition.mode &&
        (recipe.mode === "off" || plan.food === 5);
      $(id).setAttribute("aria-pressed", String(matches));
    }
  }

  function meter(name, value, tip) {
    const row = document.createElement("div");
    row.className = "region";
    row.title = tip;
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

  function results(sim, mode, plan, descriptor, labels) {
    const result = sim.result;
    const source = result.nutrition?.source || "off";
    selected(mode);
    renderPlan(descriptor, plan, labels, source);
    nutritionFields(mode, plan.survival, source);
    $("previewSource").textContent = "День " + fmt(result.day);
    $("regions").replaceChildren(...descriptor.regionOrder.map(key => {
      const region = result.regions[key];
      const note = "Нагрузка за сутки " + fmt(region.dailyLoad) + " · последняя активность в день " + fmt(region.lastActiveDay);
      return meter(labels[key] || key, region.condition, note);
    }));
    const nutrition = $("nutritionState");
    nutrition.replaceChildren();
    if (source !== "off") {
      const reserve = result.nutrition.reserve;
      const legend = document.createElement("p");
      legend.className = "note";
      legend.textContent = source === "unavailable" ? "Запас заморожен. Нет данных Survival."
        : reserve > 0 ? "Избыток питания увеличивает жировую прослойку."
        : reserve < 0 ? "Дефицит питания уменьшает объём тела." : "Запас на исходном уровне.";
      nutrition.append(meter("Запас", reserve, "Шкала питания от −1 до +1"), legend);
    }
  }

  function queueSummary(sim, definition) {
    const ui = $("sequenceResult");
    if (!sim || !definition?.steps.length) {
      ui.textContent = "";
      return;
    }
    const mins = Math.round(sim.result.day * 1440 * 1000) / 1000;
    const days = Math.floor(mins / 1440);
    const hours = Math.floor(mins % 1440 / 60);
    const minutes = Number((mins % 60).toFixed(3));
    const elapsed = [days && days + " дн.", hours && hours + " ч", minutes && fmt(minutes) + " мин"]
      .filter(Boolean).join(" ") || "0 мин";
    ui.textContent = "Рассчитано шагов " + definition.steps.length + " × " + (definition.cycles || 1) + " · в игре " + elapsed;
  }

  global.LivingPhysiqueStudio = {init, results, queueSummary, nutritionFields, pairState};
})(globalThis);
