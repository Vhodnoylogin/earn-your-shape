/* Manual actions mutate only the manual simulation. Bulk training commits after all steps succeed. */
(function (global) {
  "use strict";
  const { Simulation } = global.LivingPhysiqueWorkbench;

  function bindTraining({ $, bind, number, status, survivalSample, current, commit }) {
    const act = (op, fields) => {
      const simulation = current();
      simulation.act(op, { ...fields, survival: survivalSample() });
      return commit(simulation);
    };
    const advance = days => act("advance", { day: current().result.day + days });

    bind(
      "train",
      () =>
        act("activity", {
          day: current().result.day,
          activity: $("activity").value,
          units: number("units", Number.MIN_VALUE, 10000),
        }),
      "Действие учтено. Дневной лимит применяется отдельно к каждой области."
    );
    bind("nextDay", () => advance(1), "Прошёл один игровой день.");
    bind(
      "advanceHours",
      () => advance(number("hours", 0, 87600) / 24),
      "Игровые часы переведены вперёд. Нагрузка не добавлена."
    );
    bind(
      "rest",
      () => advance(number("restDays", 0, 3650)),
      "Время бездействия учтено, включая период сохранения формы."
    );
    bind(
      "feed",
      () =>
        act("feed", {
          day: current().result.day,
          portions: number("foodUnits", Number.MIN_VALUE, 10000),
        }),
      "Порции питания учтены C++-ядром."
    );
    bind("reset", () => act("initial", { day: 0 }), "Исходная форма восстановлена.");

    bind(
      "repeat",
      async () => {
        const simulation = current();
        const days = number("trainingDays", 1, 365),
          units = number("units", Number.MIN_VALUE, 10000),
          activity = $("activity").value,
          survival = survivalSample();
        if (!Number.isInteger(days)) throw new Error("Введите целое число дней.");
        if (simulation.scenario.steps.length + days > Simulation.maxSteps)
          throw new Error("Сценарий превысит 2048 шагов. Начните заново или сохраните отчёт.");
        const candidate = simulation.forAppend();
        for (let i = 0; i < days; i++) {
          candidate.act("activity", { day: candidate.result.day + 1, activity, units, survival });
          if (i % 10 === 0) {
            status("Тренировка: день " + (i + 1) + " из " + days);
            await new Promise(resolve => requestAnimationFrame(resolve));
          }
        }
        await commit(candidate);
      },
      "Ежедневные действия рассчитаны. На каждом дне выполнен один пакет выбранной активности."
    );
    bind(
      "roundtrip",
      async () => {
        const simulation = current();
        const before = simulation.result.state.slice();
        const result = simulation.call("decode");
        if (JSON.stringify(before) !== JSON.stringify(result.state))
          throw new Error("Байты состояния изменились после загрузки.");
      },
      "Сохранение и загрузка: байты состояния совпадают."
    );
  }

  global.LivingPhysiqueActions = { bindTraining };
})(globalThis);
