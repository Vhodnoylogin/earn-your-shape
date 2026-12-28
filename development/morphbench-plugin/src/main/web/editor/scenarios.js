/* Calibration and imports build independent candidates. The UI decides when to commit. */
(function (global) {
  "use strict";
  const { Simulation } = global.LivingPhysiqueWorkbench || require("../workbench.js");

  function normalizeScenario(value) {
    if (
      !value ||
      typeof value.activity !== "string" ||
      !Number.isInteger(value.days) ||
      value.days < 0 ||
      value.days > 365 ||
      !Number.isFinite(value.rest) ||
      value.rest < 0 ||
      value.rest > 3650 ||
      !Number.isFinite(value.units) ||
      value.units <= 0 ||
      value.units > 10000 ||
      !Number.isFinite(value.food) ||
      value.food < 0 ||
      value.food > 10000
    )
      throw new Error("Некорректный проверочный сценарий в отчёте.");
    return {
      activity: value.activity,
      days: value.days,
      rest: value.rest,
      units: value.units,
      food: value.food,
      survival: value.survival || { available: false, enabled: false, hunger: 0, wellFedThreshold: 0.2 },
    };
  }

  function calibrate(simulation, config, scenario, profile) {
    scenario = normalizeScenario(scenario);
    const candidate = new Simulation(simulation.kernel, config, profile, {
      op: "initial",
      day: 0,
      survival: scenario.survival,
    });
    for (let day = 1; day <= scenario.days; day++) {
      candidate.act("activity", {
        day,
        activity: scenario.activity,
        units: scenario.units,
        survival: scenario.survival,
      });
      if (scenario.food > 0 && ["standalone", "survival"].includes(candidate.result.nutrition?.source))
        candidate.act("feed", { day, portions: scenario.food, survival: scenario.survival });
    }
    if (scenario.rest > 0)
      candidate.act("advance", { day: candidate.result.day + scenario.rest, survival: scenario.survival });
    return candidate;
  }
  function importSimulation(simulation, data) {
    if (!data || typeof data !== "object" || Array.isArray(data))
      throw new Error("Нужен объект JSON с настройками, профилем или отчётом.");
    if (Object.hasOwn(data, "rules") && Object.hasOwn(data, "activities")) {
      return simulation.reconfigured({ ...simulation.config, settings: data });
    }
    if (typeof data.id === "string" && (Object.hasOwn(data, "morphs") || Object.hasOwn(data, "outputs"))) {
      const profiles = simulation.config.profiles.slice(),
        index = profiles.findIndex(profile => profile.id === data.id);
      if (index < 0) profiles.push(data);
      else profiles[index] = data;
      return simulation.reconfigured({ ...simulation.config, profiles });
    }
    return Simulation.fromReport(simulation.kernel, simulation.profile, data);
  }
  function importScenario(data, config, validatedScenario) {
    const names = Object.keys(config.settings.activities),
      activity = validatedScenario.activity;
    if (data.previewScenario) return normalizeScenario(data.previewScenario);
    if (names.includes(activity)) return validatedScenario;
    return {
      ...validatedScenario,
      activity: names.includes("swim") ? "swim" : (names[0] ?? ""),
      days: names.length ? validatedScenario.days : 0,
    };
  }
  const api = {
    normalizeScenario,
    calibrate,
    importSimulation,
    importScenario,
  };
  global.LivingPhysiqueScenarios = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
