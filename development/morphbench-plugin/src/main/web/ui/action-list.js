;(function (global) {
  "use strict";
  const api = global.LivingPhysiqueSequence;
  const $ = id => document.getElementById(id);

  // One choice and one number. The action fixes the unit and validation.
  const extras = [
    {key: "food", label: "Еда", unit: "шт.", amount: 1, max: api.maxOperations},
    {key: "mealWeight", label: "Еда по весу", unit: "вес", amount: .5, max: 10000, weighted: true},
    {key: "drinkWeight", label: "Напиток по весу", unit: "вес", amount: .5, max: 10000, weighted: true},
    {key: "wait", label: "Пауза", unit: "игр. ч", amount: 24, minutes: 60},
    {key: "wait/days", label: "Пауза в днях", unit: "сут.", amount: 1, minutes: 1440},
    {key: "wait/minutes", label: "Пауза в минутах", unit: "игр. мин", amount: 30, minutes: 1},
    {key: "travel/foot", label: "Быстрое перемещение пешком", unit: "игр. ч", amount: 12, minutes: 60, mounted: false},
    {key: "travel/ride", label: "Быстрое перемещение верхом", unit: "игр. ч", amount: 12, minutes: 60, mounted: true}
  ];
  const activityKey = name => "activity/" + name;

  function button(label, symbol, run) {
    const control = document.createElement("button");
    control.type = "button";
    control.title = label;
    control.setAttribute("aria-label", label);
    control.textContent = symbol;
    control.addEventListener("click", run);
    return control;
  }

  class ActionList {
    constructor(label, changed) {
      this.rows = $("sequenceRows");
      this.cycles = $("sequenceCycles");
      this.label = label;
      this.changed = changed;
      this.cycles.addEventListener("input", () => this.dirty());
      $("sequenceAdd").addEventListener("click", () => {
        const row = this.append();
        this.dirty();
        row.querySelector("select").focus();
        $("sequenceAdd").scrollIntoView({block: "nearest"});
      });
      $("sequenceClear").addEventListener("click", () => {
        this.replace([]);
        this.dirty();
        $("sequenceAdd").focus();
      });
    }
    setActivities(rows) {
      this.activities = new Map(rows.map(rule => [rule.activity, rule]));
      this.choices = new Map([...rows.map(rule => {
        const seconds = rule.unit === "realSeconds";
        return {key: activityKey(rule.activity), label: this.label(rule.activity),
          unit: seconds ? "с" : rule.unit === "integrationEvents" ? "соб." : "раз",
          amount: seconds ? 60 : 10, max: 10000, seconds};
      }), ...extras].map(item => [item.key, item]));
      for (const row of this.rows.children) this.options(row, row.querySelector("select").value);
    }
    options(row, value) {
      const select = row.querySelector("select");
      select.replaceChildren(...Array.from(this.choices.values(), item => new Option(item.label, item.key)));
      if (value && !this.choices.has(value)) select.add(new Option("Нет в матрице · " + value.slice(9), value));
      if (value) select.value = value;
      this.refresh(row, false);
    }
    refresh(row, suggest) {
      const select = row.querySelector("select"), input = row.querySelector("input");
      const item = this.choices.get(select.value);
      if (!item) return;
      const suffix = row.querySelector(".unit");
      if (suggest && suffix.textContent !== item.unit) input.value = String(item.amount);
      suffix.textContent = item.unit;
      const fractional = item.seconds || item.minutes || item.weighted;
      input.min = fractional ? "0" : "1";
      input.max = String(item.max || 3650 * 1440 / item.minutes);
      input.step = fractional ? "any" : "1";
      input.title = item.seconds ? "Реальные секунды движения" : item.label + " · " + item.unit;
      select.title = item.label;
    }
    append(step) {
      const row = document.createElement("li");
      const select = document.createElement("select");
      select.dataset.action = "";
      const amount = document.createElement("label");
      amount.className = "amount";
      const input = document.createElement("input");
      input.dataset.quantity = "";
      input.type = "number";
      const suffix = document.createElement("span");
      suffix.className = "unit";
      amount.append(input, suffix);
      const controls = document.createElement("div");
      controls.className = "sequence-controls";
      row.append(select, amount, controls);
      const move = down => {
        if (down) row.nextElementSibling?.after(row);
        else row.previousElementSibling?.before(row);
        this.dirty();
        select.focus({preventScroll: true});
      };
      controls.append(button("Переместить выше", "↑", () => move(false)),
        button("Переместить ниже", "↓", () => move(true)),
        button("Удалить действие", "×", () => {
          const focus = row.nextElementSibling || row.previousElementSibling;
          row.remove();
          this.dirty();
          (focus?.querySelector("select") || $("sequenceAdd")).focus();
        }));
      let key, quantity;
      if (step?.kind === "wait") {
        const scale = step.quantity % 1440 === 0 ? 1440 : step.quantity % 60 === 0 ? 60 : 1;
        key = extras.find(item => item.key.startsWith("wait") && item.minutes === scale).key;
        quantity = step.quantity / scale;
      } else if (step?.kind === "travel") {
        api.operationsFor(step, this.activities, 1);
        key = step.mounted ? "travel/ride" : "travel/foot";
        quantity = step.quantity / 60;
      } else if (step?.kind === "activity") {
        key = activityKey(step.activity);
        // Convert legacy minutes/cadence into explicit engine units once.
        quantity = api.operationsFor(step, this.activities, 1)[0].units;
      } else if (step?.kind === "mealWeight" || step?.kind === "drinkWeight") {
        key = step.kind;
        quantity = step.quantity;
      } else if (step?.kind === "food") {
        key = "food";
        quantity = step.quantity;
      }
      this.options(row, key);
      input.value = String(quantity ?? this.choices.get(select.value).amount);
      select.addEventListener("change", () => { this.refresh(row, true); this.dirty(); });
      input.addEventListener("input", () => this.dirty());
      select.addEventListener("keydown", event => {
        if (!event.altKey || !["ArrowUp", "ArrowDown"].includes(event.key)) return;
        event.preventDefault();
        move(event.key === "ArrowDown");
      });
      this.rows.append(row);
      return row;
    }
    update() {
      const count = this.rows.children.length;
      for (const [i, row] of Array.from(this.rows.children).entries()) {
        const [up, down] = row.querySelectorAll("button");
        up.disabled = i === 0;
        down.disabled = i === count - 1;
        row.querySelector("select").setAttribute("aria-label", "Действие " + (i + 1));
        row.querySelector("input").setAttribute("aria-label", "Количество " + (i + 1) + " · " + row.querySelector(".unit").textContent);
        row.removeAttribute("aria-invalid");
      }
      $("emptyQueue").hidden = count !== 0;
      $("sequenceAdd").disabled = count >= api.maxOperations;
      $("sequenceClear").disabled = !count;
      $("sequenceRun").disabled = !count;
      $("sequenceStatus").textContent = "";
    }
    dirty() {
      this.modified = true;
      this.update();
      this.changed();
    }
    replace(steps, cycles = 1) {
      this.rows.replaceChildren();
      this.cycles.value = String(cycles);
      for (const step of steps) this.append(step);
      this.modified = false;
      this.update();
    }
    step(row) {
      const key = row.querySelector("select").value;
      const quantity = row.querySelector("input").valueAsNumber;
      const item = this.choices.get(key);
      if (item?.mounted !== undefined) return {kind: "travel", mounted: item.mounted, quantity: quantity * item.minutes};
      if (item?.minutes) return {kind: "wait", quantity: quantity * item.minutes};
      if (item?.weighted) return {kind: key, quantity};
      if (key === "food") return {kind: "food", quantity};
      return {kind: "activity", activity: key.slice(9), quantity, unit: item?.seconds ? "seconds" : "events"};
    }
    definition(survival) {
      const steps = Array.from(this.rows.children, row => this.step(row));
      if (!steps.length) throw new Error("Добавьте действие кнопкой «+».");
      const cycles = this.cycles.valueAsNumber;
      return {steps, survival, ...(cycles === 1 ? {} : {cycles})};
    }
    highlight(index) {
      if (this.active === this.rows.children[index]) return;
      this.active?.removeAttribute("aria-current");
      this.active = this.rows.children[index];
      this.active?.setAttribute("aria-current", "step");
    }
    error(message) {
      $("sequenceStatus").classList.add("error");
      $("sequenceStatus").textContent = message;
      const match = /^Шаг (\d+)\./.exec(message);
      const row = match && this.rows.children[Number(match[1]) - 1];
      if (row) {
        row.setAttribute("aria-invalid", "true");
        row.scrollIntoView({block: "nearest"});
      }
    }
  }

  global.LivingPhysiqueActionList = ActionList;
})(globalThis);
