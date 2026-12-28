/* Serialize reports once and share the SDK save path with validated native exports. */
(function (global) {
  "use strict";
  global.LivingPhysiqueExports = function bindExports({ $, bind, host, source, view, geometry }) {
    async function prepare(filename, value, required) {
      const text = JSON.stringify(value, null, 2);
      $("report").value = text;
      $("report").closest("details").open = true;
      if (host.capabilities.includes("exports.prepare"))
        await MorphbenchAddon.request("exports.prepare", { filename, format: "json", text });
      else if (required) throw new Error("Хост не поддерживает сохранение файлов; скопируйте JSON ниже.");
    }
    async function prepareNative(filename, value) {
      // Validate the complete configuration again before preparing native files.
      view().simulation.describe();
      await prepare(filename, value, true);
    }
    bind(
      "export",
      async () => {
        const {
          simulation,
          displayed,
          pair,
          previewMode,
          validatedScenario,
          sequenceDefinition,
          sequenceSimulation,
        } = view();
        const snapshot = simulation.snapshot(source);
        snapshot.geometry = geometry();
        snapshot.previewMode = previewMode;
        snapshot.previewScenario = validatedScenario;
        snapshot.previewResult = displayed.result;
        snapshot.interactionSequence = sequenceDefinition;
        snapshot.interactionReplay = sequenceSimulation?.scenario ?? null;
        snapshot.model = pair.resource;
        snapshot.selectedModel = $("model").value;
        snapshot.previewApplied = pair.applied;
        await prepare("living-physique-workbench.json", snapshot, false);
      },
      "Отчёт подготовлен. Можно сохранить файл через Morphbench или скопировать текст."
    );
    bind(
      "exportSettings",
      () => prepareNative("settings.json", view().simulation.config.settings),
      "Подготовлен settings.json. Сохраните его в SKSE/Plugins/LivingPhysique/."
    );
    bind(
      "exportBodyProfile",
      () => {
        const profile = view().simulation.config.profiles.find(p => p.id === $("exportProfile").value);
        return prepareNative(profile.id + ".json", profile);
      },
      "Профиль подготовлен. Сохраните его в SKSE/Plugins/LivingPhysique/profiles/."
    );
    bind(
      "exportConfig",
      () => prepareNative("living-physique-configuration.json", view().simulation.config),
      "Конфигурация стенда подготовлена. Для мода используйте отдельные settings.json и файлы профилей."
    );
  };
})(globalThis);
