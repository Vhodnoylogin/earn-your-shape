/* Render confirmed results and dry-run feedback without advancing the manual clock. */
(function (global) {
  "use strict";
  const nutritionLabels = {
    off: "выключен",
    standalone: "порции стенда",
    survival: "Survival Mode",
    unavailable: "Survival Mode недоступен",
  };

  function results({ $, labels, activityName, unitsLabels, number, survivalSample }) {
    function cell(row, text, heading = false) {
      const item = document.createElement(heading ? "th" : "td");
      item.textContent = text;
      if (heading) item.scope = "row";
      row.append(item);
      return item;
    }
    function signed(value, digits = 4) {
      return (value >= 0 ? "+" : "") + value.toFixed(digits);
    }
    function coefficient(value) {
      return value === 0 ? "—" : Number(value.toPrecision(5)).toString();
    }
    function activityRow(descriptor, name) {
      return descriptor.activityMatrix.rows.find(row => row.activity === name);
    }
    function activityText(descriptor, name, units) {
      return (
        activityName(name) +
        " · " +
        units +
        " " +
        (unitsLabels[activityRow(descriptor, name)?.unit] || "единиц")
      );
    }
    function forecast(simulation, descriptor) {
      const activity = $("activity").value,
        row = activityRow(descriptor, activity),
        unit = row?.unit;
      $("unitsLabel").textContent =
        unit === "realSeconds" ? "Реальных секунд" : unit === "integrationEvents" ? "Событий API" : "Событий";
      $("activityNote").textContent =
        unit === "realSeconds"
          ? "Количество — длительность движения в реальных секундах, как при сборе нагрузки в игре. Часы стенда остаются на текущем игровом дне."
          : unit === "integrationEvents"
            ? "Активность учитывается через интеграционный API. Для кузницы автоматического определения работы у станка пока нет."
            : "Количество — число зарегистрированных боевых событий. Одно событие учитывается на текущем игровом дне.";
      for (const item of $("activityMatrix").children)
        item.classList.toggle("selected", item.dataset.activity === activity);
      $("forecast").replaceChildren();
      try {
        const units = number("units", Number.MIN_VALUE, 10000),
          candidate = simulation.call("activity", {
            day: simulation.result.day,
            activity,
            units,
            survival: survivalSample(),
          }),
          effects = candidate.effects;
        if (!effects) throw new Error("Ядро не вернуло подробности нагрузки.");
        $("forecastSummary").textContent =
          activityText(descriptor, activity, units) +
          ". Расчёт на игровом дне " +
          simulation.result.day.toFixed(3) +
          "; часы не переводятся.";
        $("forecastNutrition").textContent = effects.nutrition
          ? "Расход питания: " +
            Number(effects.nutrition.energyPortions || 0).toFixed(4) +
            " порций. Запас: " +
            signed(effects.nutrition.before) +
            " → " +
            signed(effects.nutrition.after) +
            "; изменение " +
            signed(effects.nutrition.delta) +
            " (" +
            candidate.nutrition.source +
            ")."
          : "";
        for (const name of descriptor.regionOrder) {
          const value = effects.regions[name],
            item = document.createElement("tr");
          cell(item, labels[name] || name, true);
          cell(item, value.requestedLoad.toFixed(4));
          cell(item, value.acceptedLoad.toFixed(4));
          cell(item, value.cappedLoad.toFixed(4));
          cell(item, value.remainingDailyLoad.toFixed(4));
          cell(item, signed(value.trainingDelta));
          if (value.acceptedLoad > 0) item.className = "contributes";
          $("forecast").append(item);
        }
      } catch (error) {
        $("forecastSummary").textContent = error.message;
        $("forecastNutrition").textContent = "";
      }
    }
    function renderEffects(current, descriptor) {
      $("effects").replaceChildren();
      const effects = current.result.effects;
      if (effects) {
        const action = effects.activity
          ? activityText(descriptor, effects.activity, effects.units)
          : current.trace.at(-1)?.op === "feed"
            ? "Питание"
            : "Бездействие";
        $("effectSummary").textContent =
          action +
          ". День " +
          effects.fromDay.toFixed(3) +
          " → " +
          effects.toDay.toFixed(3) +
          "; прошло " +
          effects.elapsedDays.toFixed(3) +
          " игровых суток.";
        if (effects.nutrition)
          $("effectSummary").textContent +=
            " Запас питания: " +
            signed(effects.nutrition.before) +
            " → " +
            signed(effects.nutrition.after) +
            "; расход активности " +
            Number(effects.nutrition.energyPortions || 0).toFixed(4) +
            " порций.";
        for (const name of descriptor.regionOrder) {
          const value = effects.regions[name],
            row = document.createElement("tr");
          cell(row, labels[name] || name, true);
          cell(row, signed(value.before) + " → " + signed(value.after));
          cell(row, signed(value.decayDelta));
          cell(row, signed(value.trainingDelta));
          $("effects").append(row);
        }
      } else
        $("effectSummary").textContent =
          "Для исходной формы, смены профиля и загрузки состояние показано без нового действия.";
      $("timeline").replaceChildren();
      $("timeline").start = current.trace.length;
      for (const event of current.trace.slice(-20).reverse()) {
        const item = document.createElement("li"),
          label =
            event.op === "activity"
              ? activityText(descriptor, event.activity, event.units)
              : event.op === "feed"
                ? "Питание · " + event.portions + " порций"
                : {
                    initial: "Исходная форма",
                    advance: "Пропуск времени",
                    profile: "Смена профиля",
                    import: "Загрузка состояния",
                  }[event.op] || event.op;
        item.textContent =
          "День " + (event.fromDay ?? event.day).toFixed(3) + " → " + event.day.toFixed(3) + ": " + label;
        $("timeline").append(item);
      }
    }

    function render({
      simulation,
      descriptor,
      displayed,
      sequenceSimulation,
      sequenceDefinition,
      previewMode,
      validatedScenario,
      pair,
    }) {
      $("clock").textContent = "Игровой день " + simulation.result.day.toFixed(3) + " · ручные часы";
      $("previewMode").querySelector('option[value="sequence"]').disabled = !sequenceSimulation;
      $("previewSource").textContent =
        previewMode === "calibration"
          ? "Показан проверочный сценарий: " +
            validatedScenario.days +
            " дней активности + " +
            validatedScenario.rest +
            " дней бездействия. Ручные часы и история ниже сохраняются отдельно."
          : previewMode === "sequence"
            ? "Показана рассчитанная последовательность. Изменение настроек повторяет её от исходной формы."
            : "Показан ваш сценарий на дне " +
              simulation.result.day.toFixed(3) +
              ". Изменение настроек повторяет его сохранённые шаги от исходного состояния.";
      const sequenceResult = sequenceSimulation?.result;
      $("sequenceResult").textContent = sequenceResult
        ? "Последний расчёт. Шагов: " +
          sequenceDefinition.steps.length +
          ". Прошло игровых минут: " +
          coefficient(sequenceResult.day * 1440) +
          ". Запас: " +
          signed(sequenceResult.nutrition.reserve) +
          ". Источник питания: " +
          nutritionLabels[sequenceResult.nutrition.source] +
          "."
        : "";
      $("regions").replaceChildren();
      for (const [name, value] of Object.entries(displayed.result.regions)) {
        const row = document.createElement("div");
        row.className = "region";
        const title = document.createElement("span");
        title.textContent = labels[name] || name;
        const track = document.createElement("div");
        track.className = "track";
        const marker = document.createElement("span");
        marker.className = "marker";
        marker.style.left = (value.condition + 1) * 50 + "%";
        track.append(marker);
        const number = document.createElement("span");
        number.textContent = (value.condition >= 0 ? "+" : "") + value.condition.toFixed(4);
        const quota = document.createElement("small");
        quota.textContent =
          "Нагрузка за день: " +
          value.dailyLoad.toFixed(3) +
          "; последний раз: день " +
          value.lastActiveDay.toFixed(2);
        row.append(title, track, number, quota);
        $("regions").append(row);
      }
      $("morphs").replaceChildren();
      for (const [name, value] of Object.entries(displayed.result.morphs)) {
        const row = document.createElement("tr"),
          key = document.createElement("td"),
          number = document.createElement("td");
        key.textContent = name;
        number.textContent = value.toFixed(7);
        row.append(key, number);
        $("morphs").append(row);
      }
      $("previewStatus").textContent =
        pair?.handles.length === 2
          ? "Слева — исходное тело; справа — изменённое. Вращение связано."
          : "Модели ещё не открыты. Слева будет исходная форма, справа — результат.";
      const nutrition = displayed.result.nutrition;
      $("nutritionState").textContent = nutrition
        ? "Запас питания: " +
          signed(nutrition.reserve) +
          " · источник: " +
          (nutritionLabels[nutrition.source] || nutrition.source)
        : "Питание недоступно в этом ядре.";
      forecast(simulation, descriptor);
      renderEffects(previewMode === "sequence" ? sequenceSimulation : simulation, descriptor);
    }

    return { render, forecast };
  }

  global.LivingPhysiqueResults = results;
})(globalThis);
