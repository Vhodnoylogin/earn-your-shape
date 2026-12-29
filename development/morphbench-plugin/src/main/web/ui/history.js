/* Inspect the actual last operation and the last twenty state changes. */
;(function (global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const signed = value => (value >= 0 ? "+" : "") + value.toFixed(4);

  function appendRow(id, title, values) {
    const row = document.createElement("tr");
    const heading = document.createElement("th");
    heading.scope = "row";
    heading.textContent = title;
    row.append(heading);
    for (const text of values) {
      const cell = document.createElement("td");
      cell.textContent = text;
      row.append(cell);
    }
    $(id).append(row);
    return row;
  }

  function eventName(event, activityText) {
    if (event.op === "activity") return activityText(event.activity, event.units);
    if (event.op === "feed") return "Питание · " + event.portions + " порций";
    return {initial: "Исходная форма", advance: "Пропуск времени", profile: "Смена профиля",
      import: "Загрузка состояния"}[event.op] || event.op;
  }

  function nutrition(effect) {
    if (!effect) return "";
    const delta = signed(effect.before) + " → " + signed(effect.after);
    return "Запас " + delta + ". Расход на нагрузку " + (effect.energyPortions || 0).toFixed(4) + " порц.";
  }

  function render(current, labels, activityText, order) {
    const effects = current.result.effects;
    $("effects").replaceChildren();
    if (effects) {
      const title = effects.activity ? activityText(effects.activity, effects.units)
        : current.trace.at(-1)?.op === "feed" ? "Питание" : "Бездействие";
      $("effectSummary").textContent = title + ". День " + effects.fromDay.toFixed(3) + " → " +
        effects.toDay.toFixed(3) + ". Прошло " + effects.elapsedDays.toFixed(3) + " суток. " + nutrition(effects.nutrition);
      for (const key of order) {
        const r = effects.regions[key];
        appendRow("effects", labels[key] || key, [
          signed(r.before) + " → " + signed(r.after), signed(r.decayDelta), signed(r.trainingDelta)
        ]);
      }
    } else {
      $("effectSummary").textContent = "Показано состояние без нового действия.";
    }
    const list = $("timeline");
    list.replaceChildren();
    list.start = current.trace.length;
    for (const event of current.trace.slice(-20).reverse()) {
      const item = document.createElement("li");
      item.textContent = "День " + (event.fromDay ?? event.day).toFixed(3) + " → " +
        event.day.toFixed(3) + " · " + eventName(event, activityText);
      list.append(item);
    }
  }

  global.LivingPhysiqueHistory = {render};
})(globalThis);
