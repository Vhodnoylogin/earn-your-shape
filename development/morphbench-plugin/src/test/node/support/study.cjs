// Independent day-by-day reference for the two-tab action list.
;(function(global) {
  "use strict";

  const trainDays = 21;
  const lastDay = 42;
  // Workloads use the native action units. They balance the parent region
  // with the shipped settings. Custom matrices can change that balance.
  const plans = {
    arms: {
      exercises: [{activity: "archery", units: 48}, {activity: "block", units: 70}],
      muscles: ["biceps", "triceps", "forearms"],
      morphs: ["ArmsBiceps", "ArmsBicepsBack", "ArmsFore", "Arms", "MuscleArms", "ForearmSize"]
    },
    legs: {
      exercises: [{activity: "walk", units: 700}, {activity: "sneak", units: 250}],
      muscles: ["calves", "glutes"],
      morphs: ["LegsCalfSize", "LegsGlutes", "CalfSize", "MuscleButt"]
    }
  };
  const initial = {activity: "archery", day: 14};

  function selection(value) {
    const {activity, day} = value || {};
    const area = Object.keys(plans).find(key => plans[key].exercises.some(ex => ex.activity === activity));
    if (!area || !Number.isInteger(day) || day < 0 || day > lastDay) {
      throw new Error("Выберите тренировку и целый день от 0 до 42.");
    }
    return {area, activity, day};
  }

  function supports(config, area) {
    return plans[area].exercises.every(ex => Object.hasOwn(config.settings.activities, ex.activity));
  }

  // The study acts on days 1..21. A queue starts at day 0, so advance
  // before the workload. Preserve the separate daily ticks during recovery.
  function asQueue(value, unit) {
    const {area, day, activity} = selection(value);
    const {units} = plans[area].exercises.find(ex => ex.activity === activity);
    if (!day) return {steps: [], cycles: 1};
    const wait = {kind: "wait", quantity: 1440};
    const work = {kind: "activity", activity, unit: unit === "realSeconds" ? "seconds" : "events", quantity: units};
    if (day <= trainDays) return {steps: [wait, work], cycles: day};
    const steps = [];
    for (let n = 1; n <= day; n++) {
      steps.push({...wait});
      if (n <= trainDays) steps.push({...work});
    }
    return {steps, cycles: 1};
  }

  function series(kernel, config, profile, exercise) {
    const sim = new global.LivingPhysiqueWorkbench.Simulation(kernel, config, profile);
    const days = [sim.result];
    for (let day = 1; day <= lastDay; day++) {
      days.push(day <= trainDays
        ? sim.act("activity", {day, ...exercise})
        : sim.act("advance", {day}));
    }
    return {...exercise, days, trace: sim.trace};
  }

  class Study {
    constructor(kernel) {
      this.kernel = kernel;
      this.cache = new Map();
    }
    // A successful edit/import replaces config. Scrubbing the timeline never
    // replays the history and never advances the queue or the manual clock.
    at(config, profile, value) {
      const {area, day, activity} = selection(value);
      if (!supports(config, area)) throw new Error("В настройках нет обоих действий этой программы.");
      if (config !== this.config || profile !== this.profile) {
        this.cache.clear();
        this.config = config;
        this.profile = profile;
      }
      const plan = plans[area];
      if (!this.cache.has(area)) {
        const settings = {...config.settings, nutrition: {...config.settings.nutrition, mode: "off"}};
        const base = {...config, settings};
        this.cache.set(area, plan.exercises.map(ex => series(this.kernel, base, profile, ex)));
      }
      const programs = this.cache.get(area);
      const selected = programs.find(item => item.activity === activity);
      const result = selected.days[day];
      // A save can track muscles for one family while the selected profile
      // only projects the parent region. Read the active matrix, not just the save.
      const rows = config.profiles.find(p => p.id === profile)?.matrices?.athletic?.rows || [];
      const drives = (row, key) => Boolean(row.above?.[key] || row.below?.[key]);
      const projected = plan.muscles.filter(key => rows.some(row => drives(row, key)));
      const muscles = projected.length ? plan.muscles.filter(key => Object.hasOwn(result.regions, key)) : [];
      const channels = rows.filter(row => [area, ...projected].some(key => drives(row, key))).map(row => row.output);
      const morphs = [...new Set([...plan.morphs, ...channels])].filter(name => Object.hasOwn(result.morphs, name));
      return {area, day, activity, programs, muscles, projected, morphs, result, trace: selected.trace.slice(0, day + 1)};
    }
  }

  const api = {Study, plans, initial, selection, supports, asQueue, trainDays, lastDay};
  global.LivingPhysiqueTraining = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
