;(function(global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const training = global.LivingPhysiqueTraining;
  const tabs = ["training", "sequence", "manual"];
  const tabName = mode => tabs.includes(mode) ? mode : "manual";

  function initTabs(select) {
    async function switchTo(name) {
      const scrolled = $("status").getBoundingClientRect().bottom < 0;
      await select(name);
      const panel = $($(name + "Tab").getAttribute("aria-controls"));
      if (scrolled && !panel.hidden) panel.scrollIntoView({block: "start"});
    }
    for (const name of tabs) {
      const tab = $(name + "Tab");
      tab.addEventListener("click", () => switchTo(name));
      tab.addEventListener("keydown", event => {
        if (!["ArrowLeft", "ArrowRight", "Home", "End"].includes(event.key)) return;
        event.preventDefault();
        const items = tabs.filter(key => !$(key + "Tab").disabled);
        const offset = event.key === "ArrowRight" ? 1 : -1;
        const target = event.key === "Home" ? items[0] : event.key === "End" ? items.at(-1)
          : items[(items.indexOf(name) + offset + items.length) % items.length];
        $(target + "Tab").focus();
        switchTo(target);
      });
    }
  }

  function renderTabs(mode, config) {
    const active = tabName(mode);
    for (const name of tabs) {
      const tab = $(name + "Tab");
      const selected = name === active;
      tab.tabIndex = selected ? 0 : -1;
      tab.setAttribute("aria-selected", String(selected));
      $(tab.getAttribute("aria-controls")).hidden = !selected;
    }
    $("trainingTab").disabled = !Object.keys(training.plans).some(area => training.supports(config, area));
    $("trainingTab").title = $("trainingTab").disabled ? "Для сравнения нужны два действия из одной программы." : "";
    $("previewMode").value = mode;
  }

  function pairState(pair, displayed, caption) {
    const ready = pair.handles.length === 2 && Boolean(pair.resource);
    const matching = ready && JSON.stringify(pair.applied) === JSON.stringify(displayed.result.morphs);
    $("pairState").textContent = !ready ? "Без модели" : matching ? "Пара открыта" : "Не применено";
    $("pairState").classList.toggle("ready", matching);
    $("close").disabled = !pair.handles.length;
    for (const button of document.querySelectorAll(".cameras button")) button.disabled = !ready;
    $("pairCaption").textContent = ready && !matching ? "Предыдущая форма" : caption;
    $("model").title = $("model").value;
    $("previewStatus").textContent = !ready
      ? ($("model").value ? "Нажмите «Открыть пару», чтобы сравнить формы." : "Выберите модель с TRI для сравнения в двух окнах.")
      : !matching ? "Показанная форма ещё не совпадает с расчётом."
      : "Поворот, масштаб и сдвиг обеих моделей связаны.";
  }

  function sequenceResult(sim, definition, labels, sources) {
    const target = $("sequenceDelta");
    target.replaceChildren();
    $("sequenceResult").textContent = "";
    if (!sim || !definition.steps.length) return;
    const result = sim.result;
    const elapsed = Math.round(result.day * 1440 * 100) / 100;
    const days = Math.floor(elapsed / 1440), hours = Math.floor(elapsed % 1440 / 60);
    const mins = Number((elapsed % 60).toFixed(2));
    const time = [days && days + " дн.", hours && hours + " ч", mins && mins + " мин"].filter(Boolean).join(" ") || "0 мин";
    const source = sources[result.nutrition.source] || result.nutrition.source;
    $("sequenceResult").textContent = "Шагов " + definition.steps.length + " · повторений " +
      (definition.cycles || 1) + " · " + time + " в игре · режим питания " + source +
      (result.nutrition.source === "off" ? "" : " · запас " + result.nutrition.reserve.toFixed(3));
    const regions = Object.entries(result.regions)
      .filter(([, row]) => Math.abs(row.condition) >= .00005)
      .sort((a, b) => Math.abs(b[1].condition) - Math.abs(a[1].condition));
    for (const [name, row] of regions) {
      const cell = document.createElement("span");
      const value = document.createElement("strong");
      value.textContent = (row.condition > 0 ? "+" : "") + row.condition.toFixed(4).replace(".", ",");
      value.className = row.condition > 0 ? "ink-a" : "ink-b";
      cell.append(labels[name] || name, value);
      target.append(cell);
    }
    if (!regions.length) target.textContent = "Тренированность областей осталась исходной.";
  }

  // Coalesce drag events. Before an export, model change or tab switch, wait
  // for the selected day and its confirmed host write, never a previous frame.
  class Timeline {
    constructor(paint, reportError) {
      this.paint = paint;
      this.reportError = reportError;
      this.revision = 0;
      this.current = Promise.resolve();
    }
    request() {
      this.revision++;
      clearTimeout(this.timer);
      this.timer = setTimeout(() => this.commit(), 85);
    }
    commit() {
      clearTimeout(this.timer);
      this.timer = null;
      const revision = this.revision;
      const isCurrent = () => revision === this.revision;
      this.current = this.current.then(() => {
        if (isCurrent()) return this.paint(isCurrent);
      }).catch(error => { if (isCurrent()) this.reportError(error); });
    }
    flush() {
      if (this.timer) this.commit();
      return this.current;
    }
  }

  const api = {initTabs, renderTabs, pairState, sequenceResult, Timeline};
  global.LivingPhysiqueStudio = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
