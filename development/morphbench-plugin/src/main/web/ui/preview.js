/* Own the comparison controls and invalidate measurements whenever the displayed state changes. */
(function (global) {
  "use strict";
  global.LivingPhysiquePreviewControls = function previewControls({
    $,
    bind,
    action,
    pair,
    host,
    displaySimulation,
    mode,
  }) {
    let measurement = null;
    function invalidateMeasurement() {
      measurement = null;
      $("measurement").textContent = "Форма изменилась: измерьте геометрию заново.";
    }
    async function apply(isCurrent = () => true) {
      const displayed = displaySimulation();
      const applied = await pair.apply(displayed.result.morphs, isCurrent);
      if (applied && isCurrent()) await pair.frame();
      if (!applied && !pair.handles.length) {
        $("previewStatus").textContent = "Настройки изменились во время записи. Откройте обе модели заново.";
      }
    }
    async function sync() {
      invalidateMeasurement();
      if ($("live").checked && pair.handles.length === 2) await apply();
    }
    $("model").addEventListener("change", () =>
      action(async () => {
        invalidateMeasurement();
        await pair.close();
      }, "Модель выбрана. Откройте пару для сравнения.")
    );
    bind(
      "open",
      async () => {
        invalidateMeasurement();
        if (!$("model").value) throw new Error("Выберите модель из каталога.");
        await pair.open($("model").value, Object.keys(displaySimulation().result.morphs));
        if ($("live").checked) await apply();
        else await pair.frame();
      },
      "Пара открыта. Слева исходная форма, справа результат."
    );
    bind(
      "close",
      async () => {
        invalidateMeasurement();
        await pair.close();
      },
      "Модели закрыты."
    );
    bind(
      "apply",
      async () => {
        await apply();
        invalidateMeasurement();
      },
      "Форма применена в масштабе исходного тела."
    );
    for (const [id, yaw] of [
      ["front", 0],
      ["side", 90],
      ["back", 180],
    ])
      bind(
        id,
        () => pair.frame({ yaw, pitch: 0, zoom: 1.25, pan: [0, 0] }),
        "Ракурс и масштаб обеих моделей выровнены."
      );
    bind("torso", () => pair.frame({ zoom: 2, pan: [0, -24] }), "Корпус показан крупно в одинаковом масштабе.");
    bind("align", () => pair.frame(), "Масштаб и положение выровнены по исходному телу.");
    bind(
      "geometry",
      async () => {
        if (!host.capabilities.includes("previews.geometry"))
          throw new Error("Хост не предоставляет геометрию независимой модели.");
        if (JSON.stringify(pair.applied) !== JSON.stringify(displaySimulation().result.morphs))
          throw new Error("Сначала примените показанную форму к модели, затем измерьте геометрию.");
        measurement = await pair.measure();
        measurement.previewMode = mode();
        measurement.previewState = displaySimulation().result.state.slice();
        let changed = 0,
          total = 0,
          max = 0;
        for (const shape of measurement.shapes) {
          changed += shape.changed;
          total += shape.vertices;
          max = Math.max(max, shape.maxDisplacement);
        }
        $("measurement").textContent =
          "Изменено вершин: " +
          changed +
          " / " +
          total +
          ". Максимальное смещение: " +
          max.toFixed(6) +
          " игровых единиц. Дельты TRI квантованы хостом.";
      },
      "Геометрия измерена через публичный API Morphbench."
    );

    function geometry() {
      return measurement?.epoch === pair.epoch &&
        measurement.resource === pair.resource &&
        JSON.stringify(measurement.previewState) === JSON.stringify(displaySimulation().result.state)
        ? measurement
        : null;
    }
    return { sync, apply, invalidateMeasurement, geometry };
  };
})(globalThis);
