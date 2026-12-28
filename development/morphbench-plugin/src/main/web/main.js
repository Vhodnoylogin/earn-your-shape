(async function () {
  "use strict";
  const $ = id => document.getElementById(id),
    api = globalThis.LivingPhysiqueWorkbench,
    catalog = globalThis.LivingPhysiqueCatalog;
  const scenarioApi = globalThis.LivingPhysiqueSequence;
  const { calibrate, importSimulation, importScenario } = globalThis.LivingPhysiqueScenarios;
  const {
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
  } = LivingPhysiqueControls($);
  let simulation,
    calibration,
    pair,
    host,
    descriptor,
    editor,
    busy = false,
    preview,
    actionGate = Promise.resolve(),
    releaseGate = null,
    validatedScenario = null,
    previewMode = "calibration";
  let sequenceForm,
    sequenceDefinition = null,
    sequenceSimulation = null;
  const results = LivingPhysiqueResults({ $, labels, activityName, unitsLabels, number, survivalSample });
  function renderForecast() {
    results.forecast(simulation, descriptor);
  }
  function populate() {
    descriptor = simulation.describe();
    sequenceForm.setActivities(descriptor.activityMatrix.rows);
    $("profile").replaceChildren();
    for (const p of simulation.config.profiles) {
      option($("profile"), p.id, p.id.toUpperCase() + (p.supported ? "" : " — нет морфов"));
      $("profile").lastChild.disabled = !p.supported;
    }
    $("profile").value = simulation.profile;
    const names = Object.keys(simulation.config.settings.activities);
    activityOptions($("activity"), names, $("activity").value, "run");
    restoreScenario(validatedScenario, names);
    editor.mount(simulation, descriptor, labels, activities, unitsLabels);
    $("exportProfile").replaceChildren();
    for (const p of simulation.config.profiles) option($("exportProfile"), p.id, p.id.toUpperCase());
    $("exportProfile").value = simulation.profile;
  }
  function view() {
    return {
      simulation,
      descriptor,
      displayed: displaySimulation(),
      sequenceSimulation,
      sequenceDefinition,
      previewMode,
      validatedScenario,
      pair,
    };
  }
  function render() {
    results.render(view());
  }
  function displaySimulation() {
    return previewMode === "calibration"
      ? calibration
      : previewMode === "sequence"
        ? sequenceSimulation
        : simulation;
  }
  function replaySequence(config, profile, definition = sequenceDefinition) {
    return definition ? scenarioApi.replay(simulation.kernel, config, profile, definition) : null;
  }
  function makeCalibration(config, scenario = readScenario(), profile = simulation.profile) {
    return calibrate(simulation, config, scenario, profile);
  }
  async function action(fn, message = "Готово.") {
    if (busy) return;
    busy = true;
    const controls = [...document.querySelectorAll("button,select,input")].filter(
      c => !c.disabled && !c.classList.contains("config-input") && !c.closest("#configuration")
    );
    for (const c of controls) c.disabled = true;
    status("Выполняется…");
    try {
      await editor.flush();
      actionGate = new Promise(resolve => {
        releaseGate = resolve;
      });
      await fn();
      render();
      status(message);
    } catch (error) {
      console.error(error);
      status(error.message, true);
      if (simulation) render();
    } finally {
      releaseGate?.();
      releaseGate = null;
      busy = false;
      for (const c of controls) c.disabled = false;
    }
  }
  function bind(id, fn, message) {
    $(id).addEventListener("click", () => action(fn, message));
  }
  try {
    const kernel = await api.Kernel.create(globalThis.LivingPhysiqueModule);
    activityOptions($("scenarioActivity"), Object.keys(catalog.settings.activities), "swim", "swim");
    simulation = new api.Simulation(
      kernel,
      { settings: catalog.settings, profiles: catalog.profiles },
      "himbo"
    );
    sequenceForm = new scenarioApi.SequenceForm($("sequenceRows"), $("sequenceStatus"), activityName);
    editor = new LivingPhysiqueEditor.ConfigEditor({
      simulation: () => simulation,
      validate: async (config, isCurrent) => {
        await actionGate;
        if (!isCurrent()) return;
        const scenario = readScenario(),
          candidate = simulation.reconfigured(config),
          nextCalibration = makeCalibration(config, scenario),
          nextSequence = replaySequence(config, candidate.profile);
        const nextMode = $("previewMode").value;
        const nextDisplayed =
          nextMode === "calibration" ? nextCalibration : nextMode === "sequence" ? nextSequence : candidate;
        if (pair?.handles.length === 2) pair.validateNames(Object.keys(nextDisplayed.result.morphs));
        if (!isCurrent()) return;
        simulation = candidate;
        calibration = nextCalibration;
        sequenceSimulation = nextSequence;
        validatedScenario = scenario;
        previewMode = nextMode;
        descriptor = simulation.describe();
        render();
        preview.invalidateMeasurement();
        if ($("live").checked && pair?.handles.length === 2) {
          try {
            await preview.apply(isCurrent);
          } catch (error) {
            error.configurationAccepted = true;
            throw error;
          }
        }
      },
    });
    validatedScenario = readScenario();
    calibration = makeCalibration(simulation.config, validatedScenario);
    host = await MorphbenchAddon.connect();
    const required = [
      "models.list",
      "previews.create",
      "previews.close",
      "previews.morphs.get",
      "previews.morphs.set",
      "previews.link",
      "previews.view.get",
      "previews.view.set",
      "previews.geometry",
      "previews.scene.get",
    ];
    const missingMethods = required.filter(name => !host.capabilities.includes(name));
    if (missingMethods.length)
      throw new Error("В Morphbench недоступны обязательные методы: " + missingMethods.join(", "));
    pair = new api.PreviewPair(MorphbenchAddon, host.capabilities);
    const models = await MorphbenchAddon.request("models.list");
    for (const model of models.entries) option($("model"), model.name, model.name);
    preview = LivingPhysiquePreviewControls({
      $,
      bind,
      action,
      pair,
      host,
      displaySimulation,
      mode: () => previewMode,
    });
    LivingPhysiqueExports({ $, bind, host, source: catalog.source, view, geometry: preview.geometry });
    populate();
    sequenceForm.replace(scenarioApi.example);
    render();
    $("source").textContent =
      "C++ / WASM: " +
      (catalog.source?.revision || catalog.source?.commit || "локальные исходники") +
      ". Матрицы, предварительная нагрузка и изменения состояния получены от того же C++-ядра, что используется модом.";
    $("activity").addEventListener("change", renderForecast);
    $("units").addEventListener("input", () => {
      if (!busy) renderForecast();
    });
    $("profile").addEventListener("change", () =>
      action(async () => {
        const selected = $("profile").value;
        await pair.close();
        simulation.setProfile(selected);
        calibration = makeCalibration(simulation.config, validatedScenario);
        sequenceSimulation = replaySequence(simulation.config, selected);
        populate();
        await preview.sync();
      }, "Профиль выбран. Откройте подходящую модель.")
    );
    $("sequenceAdd").addEventListener("click", () => {
      sequenceForm.append();
      sequenceForm.dirty();
    });
    $("sequenceExample").addEventListener("click", () => {
      sequenceForm.replace(scenarioApi.example);
      sequenceForm.dirty();
    });
    $("sequenceNutrition").addEventListener("click", () => {
      $("nutritionMode").closest("details").open = true;
    });
    bind(
      "sequenceRun",
      async () => {
        const definition = sequenceForm.definition(survivalSample());
        const candidate = replaySequence(simulation.config, simulation.profile, definition);
        sequenceDefinition = definition;
        sequenceSimulation = candidate;
        $("previewMode").value = "sequence";
        previewMode = "sequence";
        $("sequenceStatus").textContent = "";
        await preview.sync();
      },
      "Последовательность рассчитана от исходной формы."
    );
    LivingPhysiqueActions.bindTraining({
      $,
      bind,
      number,
      status,
      survivalSample,
      current: () => simulation,
      async commit(candidate) {
        simulation = candidate;
        $("previewMode").value = "actual";
        previewMode = "actual";
        await preview.sync();
      },
    });
    $("importFile").addEventListener("change", () =>
      action(async () => {
        const file = $("importFile").files[0];
        if (!file) return;
        $("importFile").value = "";
        if (file.size > 4194304) throw new Error("Файл превышает 4 МиБ. Лимит конфигурации C++ — 1 МиБ.");
        const data = JSON.parse(await file.text());
        // Validate candidate before closing the current preview or replacing state.
        const candidate = importSimulation(simulation, data),
          nextScenario = importScenario(data, candidate.config, validatedScenario);
        const nextCalibration = makeCalibration(candidate.config, nextScenario, candidate.profile);
        const keepSequence =
          !data.state && !data.config && (Object.hasOwn(data, "rules") || typeof data.id === "string");
        const nextDefinition = keepSequence ? sequenceDefinition : (data.interactionSequence ?? null);
        const nextSequence = replaySequence(candidate.config, candidate.profile, nextDefinition);
        if (data.previewMode === "sequence" && !nextSequence)
          throw new Error("В отчёте нет показанной последовательности.");
        if (pair.handles.length === 2 && candidate.profile === simulation.profile) {
          pair.validateNames(Object.keys(candidate.result.morphs));
        } else if (pair.handles.length) {
          await pair.close();
        }
        simulation = candidate;
        calibration = nextCalibration;
        validatedScenario = nextScenario;
        sequenceDefinition = nextDefinition;
        sequenceSimulation = nextSequence;
        if (
          data.previewMode === "calibration" ||
          data.previewMode === "actual" ||
          data.previewMode === "sequence"
        )
          previewMode = data.previewMode;
        else if (data.state) previewMode = "actual";
        else if (previewMode === "sequence" && !sequenceSimulation) previewMode = "calibration";
        $("previewMode").value = previewMode;
        populate();
        await preview.sync();
        if (!keepSequence) {
          sequenceForm.replace(sequenceDefinition?.steps ?? scenarioApi.example);
          $("sequenceStatus").textContent = "";
        }
      }, "JSON проверен C++-ядром и загружен.")
    );
    $("nutritionMode").addEventListener("change", () => editor.schedule());
    for (const id of [
      "scenarioActivity",
      "scenarioUnits",
      "scenarioDays",
      "scenarioRest",
      "scenarioFood",
      "survivalSample",
      "survivalHunger",
      "survivalThreshold",
    ]) {
      $(id).addEventListener("input", () => {
        $("previewMode").value = "calibration";
        editor.schedule();
      });
    }
    $("previewMode").addEventListener("change", () =>
      action(() => {
        previewMode = $("previewMode").value;
        return preview.sync();
      }, "Источник формы выбран.")
    );
    status("C++ → WebAssembly готово. Выберите профиль и модель.");
  } catch (error) {
    console.error(error);
    status(error.message, true);
    for (const c of document.querySelectorAll("button,select,input")) c.disabled = true;
  }
})();
