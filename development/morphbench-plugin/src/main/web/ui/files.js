/* Only native JSON goes into the mod ZIP. Keep snapshots (including source,
 * operations and optional measured geometry) in a separate workbench file. */
;(function (global) {
  "use strict";
  const prefix = "SKSE/Plugins/LivingPhysique/";
  const json = value => JSON.stringify(value, null, 2) + "\n";
  // An expanded report can exceed the host's download budget. Keep all
  // commands and state. Derived history and repeated fields can be rebuilt.
  function downloadText(value, limit) {
    const fits = text => !limit || new TextEncoder().encode(text).length <= limit;
    const pretty = json(value);
    if (fits(pretty)) return pretty;
    const compact = JSON.stringify(value);
    if (fits(compact) || value.kind !== "earn-your-shape-simulation") return compact;
    const {interactionReplay, previewResult, trace, ...rest} = value;
    const unique = JSON.stringify({...rest, trace});
    if (fits(unique)) return unique;
    const trimmed = JSON.stringify({...rest, trace: trace.slice(-20), traceTruncated: true});
    if (fits(trimmed)) return trimmed;
    return compact;
  }
  const filename = id => {
    if (typeof id !== "string" || !id || /[<>:"/\\|?*\x00-\x1f]/.test(id) ||
        /^(?:\.{1,2}|(?:con|prn|aux|nul|com[1-9¹²³]|lpt[1-9¹²³])(?:\..*)?)$/i.test(id) ||
        /[. ]$/.test(id) || new TextEncoder().encode(id + ".json").length > 255) {
      throw new Error("Имя профиля нельзя использовать для файла в Skyrim. Исправьте id в JSON.");
    }
    return id + ".json";
  };

  function entriesFor(config) {
    const items = [];
    const seen = new Set();
    function add(path, value) {
      const key = path.normalize("NFC").toLowerCase();
      if (seen.has(key)) throw new Error("Совпадают имена файлов профилей. Проверьте регистр и id.");
      seen.add(key);
      items.push({path: prefix + path, data: new TextEncoder().encode(json(value)).buffer});
    }
    add("settings.json", config.settings);
    for (const profile of config.profiles) {
      if (profile.supported) add("profiles/" + filename(profile.id), profile);
    }
    return items;
  }

  async function exportMatrix(sdk, host, simulation) {
    if (!host.capabilities.includes("exports.prepareZip")) {
      throw new Error("Хост не поддерживает ZIP. Сохраните settings.json и профили по отдельности.");
    }
    simulation.describe();
    const entries = entriesFor(simulation.config);
    const answer = await sdk.request("exports.prepareZip", {filename: "EarnYourShape-Matrix.zip", entries});
    if (!answer?.prepared || answer.format !== "zip") throw new Error("MorphBench не подтвердил подготовку архива.");
    return entries.length - 1;
  }

  // Loading only settings or one body preserves the current exercise history.
  // Older reports can carry a verified daily calibration or a manual timeline.
  function read(data, current, definition) {
    if (!data || typeof data !== "object" || Array.isArray(data)) {
      throw new Error("Нужен объект JSON с настройками, профилем или отчётом.");
    }
    const kernel = current.kernel;
    const replay = (config, profile, plan) => global.LivingPhysiqueSequence.replay(kernel, config, profile, plan);
    if ((Object.hasOwn(data, "rules") && Object.hasOwn(data, "activities")) ||
        (typeof data.id === "string" && (Object.hasOwn(data, "morphs") || Object.hasOwn(data, "outputs")))) {
      const config = structuredClone(current.config);
      if (typeof data.id === "string") {
        const index = config.profiles.findIndex(profile => profile.id === data.id);
        if (index < 0) config.profiles.push(data);
        else config.profiles[index] = data;
      } else config.settings = data;
      const simulation = definition ? replay(config, current.profile, definition) : current.reconfigured(config);
      return {simulation, definition, keep: true};
    }
    let simulation = new global.LivingPhysiqueWorkbench.Simulation(kernel, current.config, current.profile);
    simulation.import(data);
    if (data.previewMode === "sequence" && !data.interactionSequence) {
      throw new Error("В отчёте нет показанной последовательности.");
    }
    if (data.interactionSequence && (!data.previewMode || data.previewMode === "sequence")) {
      const plan = data.interactionSequence;
      const result = replay(simulation.config, simulation.profile, plan);
      if (data.state && data.kind === "earn-your-shape-simulation" &&
          JSON.stringify(result.result.state) !== JSON.stringify(simulation.result.state)) {
        throw new Error("Последовательность не соответствует состоянию отчёта.");
      }
      return {simulation: result, definition: plan, keep: false};
    }
    if (data.previewMode === "calibration" && data.previewScenario) {
      simulation = global.LivingPhysiqueProgram.replay(kernel, simulation.config, simulation.profile, data.previewScenario);
    }
    return {simulation, definition: null, keep: false};
  }

  function report(simulation, definition, measurement, pair, source, selectedModel) {
    const data = simulation.snapshot(source);
    data.geometry = measurement?.epoch === pair.epoch && measurement.resource === pair.resource &&
      JSON.stringify(measurement.previewState) === JSON.stringify(simulation.result.state) ? measurement : null;
    data.previewMode = definition ? "sequence" : "actual";
    data.previewResult = simulation.result;
    data.interactionSequence = definition;
    data.interactionReplay = definition ? simulation.scenario : null;
    data.model = pair.resource;
    data.selectedModel = selectedModel;
    data.previewApplied = pair.applied;
    if (definition) data.kind = "earn-your-shape-simulation";
    return data;
  }

  const api = {downloadText, entriesFor, exportMatrix, filename, json, read, report};
  global.LivingPhysiqueFiles = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
