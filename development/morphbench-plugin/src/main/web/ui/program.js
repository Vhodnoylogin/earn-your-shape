/* The day planner only schedules operations. The same C++ simulation as the
 * game owns the clock, daily limits, muscle response, food and survival. */
;(function (global) {
  "use strict";
  const neutral = {available: false, enabled: false, hunger: 0, wellFedThreshold: 0.2};

  function normalize(input) {
    const within = (value, max) => Number.isFinite(value) && value >= 0 && value <= max;
    if (!input || typeof input.activity !== "string" ||
        !Number.isInteger(input.days) || !within(input.days, 365) ||
        !within(input.rest, 3650) || !within(input.units, 10000) || !within(input.food, 10000)) {
      throw new Error("Проверьте срок, нагрузку и питание в плане тренировок.");
    }
    const {activity, days, rest, units, food, survival} = input;
    return {activity, days, rest, units, food, survival: survival || {...neutral}};
  }

  function replay(kernel, config, profile, input) {
    const plan = normalize(input);
    const {activity, days, rest, units, food, survival} = plan;
    const sim = new global.LivingPhysiqueWorkbench.Simulation(kernel, config, profile);
    sim.act("initial", {day: 0, survival});
    const source = sim.result.nutrition?.source;
    const meals = food > 0 && (source === "standalone" || source === "survival");
    // A daily total may span several meals. Avoid introducing a new limit on
    // old profiles. Each feed must satisfy the current per-meal maximum.
    const maxMeal = meals ? sim.describe().nutrition.maxMeal : 0;
    const feeds = meals ? Math.ceil(food / maxMeal) : 0;
    if ((1 + feeds) * days + (rest > 0 ? 1 : 0) > 2048) {
      throw new Error("Для этого плана нужно больше 2048 шагов. Уменьшите число дней или порций.");
    }
    if (units && days && !Object.hasOwn(config.settings.activities, activity)) {
      throw new Error("Выберите действие из текущих настроек.");
    }
    for (let day = 1; day <= days; day++) {
      if (units > 0) sim.act("activity", {day, activity, units, survival});
      else sim.act("advance", {day, survival});
      for (let meal = 0; meal < feeds; meal++) {
        const portions = meal + 1 === feeds ? food - meal * maxMeal : maxMeal;
        if (portions > 0) sim.act("feed", {day, portions: Math.min(portions, maxMeal), survival});
      }
    }
    if (rest > 0) sim.act("advance", {day: sim.result.day + rest, survival});
    return sim;
  }

  global.LivingPhysiqueProgram = {normalize, replay};
  if (typeof module === "object" && module.exports) module.exports = global.LivingPhysiqueProgram;
})(globalThis);
