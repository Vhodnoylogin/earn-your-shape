;(function (global) {
  "use strict";

  const { Simulation } = global.LivingPhysiqueWorkbench || require("./workbench.js");
  const maxOperations = Simulation.maxSteps;
  const minutesPerDay = 24 * 60;
  const example = [
    {kind: "wait", quantity: minutesPerDay},
    {kind: "activity", activity: "swim", quantity: 600, unit: "seconds"}
  ];

  function operationsFor(step, activities, portion) {
    const {kind, quantity} = step || {};
    if (!Number.isFinite(quantity) || quantity <= 0) throw new Error("Введите положительное количество.");
    if (kind === "wait" || kind === "travel") {
      if (quantity > 3650 * minutesPerDay) throw new Error("Интервал ограничен 3650 игровыми сутками.");
      if (kind === "travel") {
        if (typeof step.mounted !== "boolean") throw new Error("Укажите способ быстрого перемещения.");
        return [{op: "travel", days: quantity / minutesPerDay, mounted: step.mounted}];
      }
      return [{op: "advance", days: quantity / minutesPerDay}];
    }
    if (kind === "mealWeight" || kind === "drinkWeight") {
      if (quantity > 10000) throw new Error("Максимальный вес предмета 10000.");
      return [{op: "feed", weight: quantity, drink: kind === "drinkWeight"}];
    }
    if (kind === "food") {
      if (!Number.isSafeInteger(quantity) || quantity > maxOperations) throw new Error("Введите целое число предметов еды от 1 до 2048.");
      return Array.from({length: quantity}, () => ({op: "feed", portions: portion}));
    }
    const activity = activities.get(step.activity);
    if (kind !== "activity" || !activity) throw new Error("Выберите действие из текущих настроек.");
    const realSeconds = activity.unit === "realSeconds";
    const byDuration = step.unit === "minutes";
    const validUnit = realSeconds ? byDuration || step.unit === "seconds"
      : step.unit === "events" || (byDuration && activity.unit === "events");
    if (!validUnit) throw new Error("Единица не соответствует действию.");
    if (!realSeconds && byDuration && (!Number.isFinite(step.hitsPerMinute) || step.hitsPerMinute <= 0)) {
      throw new Error("Введите положительную частоту засчитываемых попаданий.");
    }
    const units = !byDuration ? quantity : realSeconds ? quantity * 60 : Math.round(quantity * step.hitsPerMinute);
    if (!Number.isFinite(units) || units <= 0 || units > 10000 || (!realSeconds && !Number.isInteger(units))) {
      throw new Error(realSeconds ? "Допускается до 10 000 реальных секунд движения за шаг." : "Допускается от 1 до 10 000 целых событий за шаг.");
    }
    return [{op: "activity", activity: step.activity, units}];
  }

  function prepare(kernel, config, profile, definition) {
    if (!Array.isArray(definition?.steps) || definition.steps.length > maxOperations || !definition.survival) {
      throw new Error("Некорректная последовательность в отчёте.");
    }
    const cycles = definition.cycles === undefined ? 1 : definition.cycles;
    if (!Number.isSafeInteger(cycles) || cycles < 1 || cycles > maxOperations) {
      throw new Error("Укажите от 1 до 2048 целых повторений.");
    }
    const simulation = new Simulation(kernel, config, profile, {op: "initial", day: 0, survival: definition.survival});
    const descriptor = simulation.describe();
    const activities = new Map(descriptor.activityMatrix.rows.map(row => [row.activity, row]));
    const plan = [];
    for (const [index, step] of definition.steps.entries()) {
      try {
        const operations = operationsFor(step, activities, descriptor.nutrition.foodPortion);
        if ((plan.length + operations.length) * cycles > maxOperations) throw new Error("Превышен лимит 2048 операций с учётом повторений и предметов еды.");
        for (const operation of operations) plan.push({index, operation});
      } catch (error) {
        throw new Error(`Шаг ${index + 1}. ${error.message}`, {cause: error});
      }
    }
    const steps = [], rows = [];
    let day = simulation.result.day;
    for (let pass = 0; pass < cycles; pass++) {
      for (const {index, operation} of plan) {
        const {op, days = 0, ...fields} = operation;
        rows.push({index, pass, from: day});
        day += days;
        steps.push({op, day, ...fields, survival: definition.survival});
      }
    }
    return {simulation, steps, rows};
  }

  function replay(kernel, config, profile, definition) {
    const {simulation, steps} = prepare(kernel, config, profile, definition);
    return simulation.replay(steps);
  }

  global.LivingPhysiqueSequence = {example, maxOperations, operationsFor, prepare, replay};
  if (typeof module === "object" && module.exports) module.exports = global.LivingPhysiqueSequence;
})(globalThis);
