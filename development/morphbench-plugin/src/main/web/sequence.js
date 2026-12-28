;(function (global) {
  "use strict";

  const maxOperations = 2048;
  const minutesPerDay = 24 * 60;
  const example = [
    {kind: "activity", activity: "swim", quantity: 5, unit: "minutes"},
    {kind: "activity", activity: "melee", quantity: 10, unit: "minutes", hitsPerMinute: 12},
    {kind: "food", quantity: 4},
    {kind: "wait", quantity: 30}
  ];

  function operationsFor(step, activities, portion) {
    const {kind, quantity} = step || {};
    if (!Number.isFinite(quantity) || quantity <= 0) throw new Error("Введите положительное количество.");
    if (kind === "wait") {
      if (quantity > 3650 * minutesPerDay) throw new Error("Интервал ограничен 3650 игровыми сутками.");
      return [{op: "advance", days: quantity / minutesPerDay}];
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

  function replay(kernel, config, profile, definition) {
    if (!Array.isArray(definition?.steps) || definition.steps.length > maxOperations || !definition.survival) {
      throw new Error("Некорректная последовательность в отчёте.");
    }
    const cycles = definition.cycles === undefined ? 1 : definition.cycles;
    if (!Number.isSafeInteger(cycles) || cycles < 1 || cycles > maxOperations) {
      throw new Error("Укажите от 1 до 2048 целых повторений.");
    }
    const simulation = new global.LivingPhysiqueWorkbench.Simulation(kernel, config, profile);
    simulation.act("initial", {day: 0, survival: definition.survival});
    const descriptor = simulation.describe();
    const activities = new Map(descriptor.activityMatrix.rows.map(row => [row.activity, row]));
    const plan = [];
    for (const [index, step] of definition.steps.entries()) {
      try {
        const operations = operationsFor(step, activities, descriptor.nutrition.foodPortion);
        if ((plan.length + operations.length) * cycles > maxOperations) throw new Error("Превышен лимит 2048 операций с учётом повторений и предметов еды.");
        plan.push(...operations);
      } catch (error) {
        throw new Error(`Шаг ${index + 1}. ${error.message}`, {cause: error});
      }
    }
    for (let pass = 0; pass < cycles; pass++) {
      for (const {op, days = 0, ...fields} of plan) {
        simulation.act(op, {day: simulation.result.day + days, ...fields, survival: definition.survival});
      }
    }
    return simulation;
  }

  class SequenceForm {
    constructor(rows, description, activityName, cycles, changed) {
      this.rows = rows;
      this.description = description;
      this.activityName = activityName;
      this.activityRows = [];
      this.changed = changed;
      this.cycles = cycles;
      cycles.addEventListener("input", () => this.dirty());
    }

    setActivities(activityRows) {
      this.activityRows = activityRows;
      for (const row of this.rows.children) this.refreshChoices(row);
    }

    replace(steps, cycles = 1) {
      this.rows.replaceChildren();
      this.modified = false;
      this.description.textContent = "";
      this.description.classList.remove("error");
      this.cycles.value = String(cycles);
      for (const step of steps) this.append(step);
      this.updateCount();
    }

    updateCount() {
      const count = this.rows.children.length;
      for (const row of this.rows.children) {
        const [up, down] = row.querySelectorAll(".sequence-controls button");
        up.disabled = !row.previousElementSibling;
        down.disabled = !row.nextElementSibling;
      }
      document.getElementById("stepCount").textContent = "Шагов · " + count;
      document.getElementById("emptyQueue").hidden = count !== 0;
      document.getElementById("sequenceExample").textContent = count ? "Добавить пример" : "Загрузить пример";
    }

    dirty() {
      this.modified = true;
      this.updateCount();
      this.changed();
      this.description.classList.remove("error");
      this.description.textContent = "Очередь изменена. Нажмите «Показать итог» для пересчёта.";
    }

    refreshChoices(row, value = row.querySelector("[data-action]").value) {
      const select = row.querySelector("[data-action]");
      select.replaceChildren(...this.activityRows.map(activity => new Option(this.activityName(activity.activity), `activity/${activity.activity}`)),
        new Option("Еда", "food"), new Option("Пауза", "wait"));
      if (![...select.options].some(option => option.value === value) && value) {
        select.add(new Option(`${value.slice("activity/".length)} (нет в настройках)`, value));
      }
      if (value) select.value = value;
      this.refreshFields(row);
    }

    refreshFields(row) {
      const choice = row.querySelector("[data-action]").value;
      const activity = this.activityRows.find(rule => `activity/${rule.activity}` === choice);
      const unit = row.querySelector("[data-unit]");
      const quantity = row.querySelector("[data-quantity]");
      const combat = activity?.unit === "events";
      unit.closest("label").hidden = !combat;
      row.querySelector("[data-motion-unit]").closest("label").hidden = activity?.unit !== "realSeconds";
      row.querySelector("[data-wait-unit]").closest("label").hidden = choice !== "wait";
      row.querySelector("[data-rate]").closest("label").hidden = !combat || unit.value !== "minutes";
      let caption = "События";
      if (choice === "food") caption = "Предметов еды";
      else if (choice === "wait" || activity?.unit === "realSeconds") caption = "Длительность";
      else if (combat && unit.value === "minutes") caption = "Минут";
      row.querySelector("[data-quantity-caption]").textContent = caption;
      quantity.step = caption === "События" || choice === "food" ? "1" : "any";
    }

    append(step = {kind: "activity", activity: this.activityRows[0]?.activity, quantity: 1, unit: "events"}) {
      const row = document.createElement("li");
      const fields = document.createElement("div");
      fields.className = "row sequence-fields";
      const controls = document.createElement("div");
      controls.className = "sequence-controls";
      row.append(fields, controls);

      function field(caption, tag, role) {
        const label = document.createElement("label");
        const title = document.createElement("span");
        title.textContent = caption;
        const input = document.createElement(tag);
        input.dataset[role] = "";
        if (role === "quantity") title.dataset.quantityCaption = "";
        if (tag === "input") {
          input.type = "number";
          input.min = "0";
          input.step = "any";
        }
        label.append(title, input);
        fields.append(label);
        return input;
      }

      field("Действие", "select", "action");
      const unit = field("Единица", "select", "unit");
      unit.append(new Option("События", "events"), new Option("Длительность", "minutes"));
      unit.value = step.unit === "minutes" ? "minutes" : "events";
      const motionUnit = field("Реальное время", "select", "motionUnit");
      motionUnit.append(new Option("Минуты", "minutes"), new Option("Секунды", "seconds"));
      motionUnit.value = step.unit === "seconds" ? "seconds" : "minutes";
      const waitUnit = field("Игровое время", "select", "waitUnit");
      waitUnit.append(new Option("Минуты", "1"), new Option("Часы", "60"), new Option("Дни", String(minutesPerDay)));
      const scale = step.kind !== "wait" ? 1 : step.quantity % minutesPerDay === 0 ? minutesPerDay : step.quantity % 60 === 0 ? 60 : 1;
      waitUnit.value = String(scale);
      field("Количество", "input", "quantity").value = String(step.quantity / scale);
      field("Событий/мин", "input", "rate").value = String(step.hitsPerMinute ?? 12);
      const choice = step.kind === "activity" ? (step.activity ? `activity/${step.activity}` : "") : step.kind;
      this.refreshChoices(row, choice);
      fields.addEventListener("input", () => { this.refreshFields(row); this.dirty(); });

      const addButton = (text, accessible, act) => {
        const button = document.createElement("button");
        button.type = "button";
        button.className = "secondary";
        button.textContent = text;
        button.setAttribute("aria-label", accessible);
        button.addEventListener("click", () => { act(); this.dirty(); });
        controls.append(button);
      };
      addButton("↑", "Переместить шаг выше", () => row.previousElementSibling?.before(row));
      addButton("↓", "Переместить шаг ниже", () => row.nextElementSibling?.after(row));
      addButton("Копия", "Скопировать шаг", () => row.after(this.append(this.step(row))));
      addButton("Удалить", "Удалить шаг", () => row.remove());
      this.rows.append(row);
      return row;
    }

    step(row) {
      const choice = row.querySelector("[data-action]").value;
      const quantity = row.querySelector("[data-quantity]").valueAsNumber;
      if (choice === "food") return {kind: choice, quantity};
      if (choice === "wait") return {kind: choice, quantity: quantity * Number(row.querySelector("[data-wait-unit]").value)};
      const activity = choice.slice("activity/".length);
      const activityUnit = this.activityRows.find(rule => rule.activity === activity)?.unit;
      const unit = activityUnit === "realSeconds" ? row.querySelector("[data-motion-unit]").value :
        activityUnit === "events" ? row.querySelector("[data-unit]").value : "events";
      const step = {kind: "activity", activity, quantity, unit};
      if (activityUnit === "events" && unit === "minutes") step.hitsPerMinute = row.querySelector("[data-rate]").valueAsNumber;
      return step;
    }

    definition(survival) {
      const steps = [...this.rows.children].map(row => this.step(row));
      const cycles = this.cycles.valueAsNumber;
      return {steps, survival, ...(cycles === 1 ? {} : {cycles})};
    }
  }

  global.LivingPhysiqueSequence = {SequenceForm, example, replay};
  if (typeof module === "object" && module.exports) module.exports = global.LivingPhysiqueSequence;
})(globalThis);
