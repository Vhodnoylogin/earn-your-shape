/* Shared inputs and labels for manual actions, calibration and replay. */
(function (global) {
  "use strict";
  global.LivingPhysiqueControls = function controls($) {
    const { normalizeScenario } = global.LivingPhysiqueScenarios;
    const labels = {
      arms: "Руки",
      shoulders: "Плечи",
      chest: "Грудь",
      core: "Корпус",
      back: "Спина",
      legs: "Ноги",
    };
    const activities = {
      walk: "Ходьба",
      run: "Бег",
      sprint: "Спринт",
      swim: "Плавание",
      sneak: "Скрытность",
      melee: "Удары",
      powerAttack: "Силовые удары",
      archery: "Стрельба",
      block: "Блокирование",
      smithing: "Кузница (API)",
    };
    const unitsLabels = { realSeconds: "реальных секунд", events: "событий", integrationEvents: "событий API" };
    function status(text, error = false) {
      $("status").textContent = text;
      $("status").classList.toggle("error", error);
    }
    function option(select, value, text) {
      const item = document.createElement("option");
      item.value = value;
      item.textContent = text;
      select.append(item);
    }
    function activityName(name) {
      return Object.hasOwn(activities, name) ? activities[name] : name;
    }
    function activityOptions(select, names, preferred, fallback) {
      select.replaceChildren();
      for (const name of names) option(select, name, activityName(name));
      select.value = names.includes(preferred)
        ? preferred
        : names.includes(fallback)
          ? fallback
          : (names[0] ?? "");
    }
    function number(id, min, max) {
      const value = Number($(id).value);
      if (!$(id).value || !Number.isFinite(value) || value < min || value > max)
        throw new Error("Допустимый диапазон " + min + "…" + max + ".");
      return value;
    }
    function readScenario() {
      const days = number("scenarioDays", 0, 365),
        rest = number("scenarioRest", 0, 3650),
        units = number("scenarioUnits", Number.MIN_VALUE, 10000),
        food = number("scenarioFood", 0, 10000);
      if (!Number.isInteger(days)) throw new Error("В проверочном сценарии нужны целые дни тренировок.");
      if (days > 0 && !$("scenarioActivity").value) throw new Error("Выберите действие проверочного сценария.");
      return normalizeScenario({
        activity: $("scenarioActivity").value,
        days,
        rest,
        units,
        food,
        survival: survivalSample(),
      });
    }
    function survivalSample() {
      const mode = $("survivalSample").value;
      return {
        available: mode === "manual",
        enabled: mode !== "none",
        hunger: number("survivalHunger", 0, 1),
        wellFedThreshold: number("survivalThreshold", 0, 0.999999),
      };
    }
    function restoreScenario(scenario, names) {
      activityOptions($("scenarioActivity"), names, scenario.activity, "swim");
      for (const [id, key] of [
        ["scenarioDays", "days"],
        ["scenarioRest", "rest"],
        ["scenarioUnits", "units"],
        ["scenarioFood", "food"],
      ])
        $(id).value = scenario[key];
      const sample = scenario.survival;
      $("survivalSample").value = sample.enabled ? (sample.available ? "manual" : "missing") : "none";
      $("survivalHunger").value = sample.hunger;
      $("survivalThreshold").value = sample.wellFedThreshold ?? 0.2;
    }

    return {
      labels,
      activities,
      unitsLabels,
      status,
      option,
      activityName,
      activityOptions,
      number,
      readScenario,
      survivalSample,
      restoreScenario,
    };
  };
})(globalThis);
