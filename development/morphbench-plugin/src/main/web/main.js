;(async function (global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const catalog = global.LivingPhysiqueCatalog;
  const {Simulation, Kernel, PreviewPair} = global.LivingPhysiqueWorkbench;
  const sequence = global.LivingPhysiqueSequence, modelList = global.LivingPhysiqueModels;
  const files = global.LivingPhysiqueFiles, studio = global.LivingPhysiqueStudio;
  const sdk = global.MorphbenchAddon;
  // Keep per-choice edits when comparing the same action list in both modes.
  // Never include UI choices or alternate profile IDs in a game export.
  const drafts = new Map();
  let training = "standard";
  let current, descriptor, pair, editor, form, host, scene, models, player;
  let busy = false, definition = null, measurement = null;

  function message(id, text, error = false) {
    $(id).textContent = text;
    $(id).classList.toggle("error", error);
    $(id).classList.remove("local");
  }
  function clearMeasurement() {
    measurement = null;
    $("measurement").textContent = "";
  }
  function update() {
    studio.results(current, descriptor, form.modified);
    studio.pairState(pair, current);
    studio.hints();
    $("exportMatrix").disabled = busy || !editor.valid || !host.capabilities.includes("exports.prepareZip");
  }
  function mount(keepModel = false) {
    const profile = current.profile;
    descriptor = current.describe();
    $("trainingMode").value = training;
    form.setActivities(descriptor.activityMatrix.rows);
    for (const id of ["profile", "exportProfile"]) {
      const options = current.config.profiles.filter(item => item.supported).map(item => new Option(item.id.toUpperCase(), item.id));
      $(id).replaceChildren(...options);
      $(id).value = profile;
    }
    modelList.mount($("model"), models.entries, profile, scene, keepModel ? $("model").value : "");
    $("profileTitle").textContent = profile.toUpperCase();
    const supported = current.config.profiles.filter(item => item.supported).length;
    $("matrixProfile").textContent = "Профилей в ZIP · " + supported;
    editor.mount(current, descriptor, studio.labels, studio.activities, studio.units);
    clearMeasurement();
    message("fileStatus", host.capabilities.includes("exports.prepareZip") ? ""
      : "Хост не поддерживает ZIP. Используйте отдельные JSON.");
  }
  function changed() {
    message("status", "");
    message("sequenceStatus", "");
    if (!$("results").hidden) $("resultTitle").textContent = "Прошлый результат · день " + studio.fmt(current.result.day);
    studio.hints();
  }

  // Hold the visible inputs stable while awaiting host replies. The transport
  // stays usable, and editing a matrix draft remains independently debounced.
  function lock(value) {
    busy = value;
    if (value) document.body.setAttribute("aria-busy", "true");
    else document.body.removeAttribute("aria-busy");
    for (const element of [document.querySelector("nav"), $("common"), $("program"), $("configuration")]) {
      element.inert = value;
    }
    $("open").disabled = value;
    $("sequenceRun").disabled = value || !form.rows.children.length;
    $("exportMatrix").disabled = value || !editor.valid || !host.capabilities.includes("exports.prepareZip");
  }
  async function action(fn, {allowInvalid = false, file = false, simulation = false} = {}) {
    if (busy) return;
    const focus = document.activeElement;
    lock(true);
    message("status", "");
    message("fileStatus", "");
    try {
      if (!await editor.flush() && !allowInvalid) throw new Error("Исправьте настройки во вкладке «Матрица».");
      const text = await fn();
      message("status", text || "Готово.");
      if (file) message("fileStatus", text || "");
    } catch (error) {
      if (simulation) form.error(error.message);
      if (file) message("fileStatus", error.message, true);
      message("status", error.message, true);
      // Keep one visible error next to the relevant primary action.
      if (simulation || file) $("status").classList.add("local");
    } finally {
      lock(false);
      update();
      if (document.activeElement === document.body && focus?.isConnected) focus.focus({preventScroll: true});
    }
  }
  function click(id, fn, options) {
    $(id).addEventListener("click", () => action(fn, options));
  }

  function setupEditor() {
    return new global.LivingPhysiqueEditor.ConfigEditor({
      simulation: () => current,
      settled(valid) {
        $("exportMatrix").disabled = busy || !valid || !host.capabilities.includes("exports.prepareZip");
      },
      pending() {
        $("exportMatrix").disabled = true;
        message("status", "");
        message("fileStatus", "");
      },
      async validate(config, isCurrent) {
        if (!isCurrent()) return;
        let candidate;
        if (definition) {
          const pass = sequence.prepare(current.kernel, config, current.profile, definition);
          candidate = pass.simulation;
          let last = performance.now();
          for (const _ of candidate.groups(pass.steps)) {
            if (performance.now() - last > 14) {
              await new Promise(resolve => requestAnimationFrame(resolve));
              if (!isCurrent()) return;
              last = performance.now();
            }
          }
        } else candidate = current.reconfigured(config);
        const info = candidate.describe();
        if (pair.handles.length === 2) pair.validateNames(info.morphMatrix.rows.map(row => row.name));
        if (!isCurrent()) return;
        current = candidate;
        descriptor = info;
        clearMeasurement();
        try {
          await player.apply(current, undefined, isCurrent);
        } catch (error) {
          error.configurationAccepted = true;
          throw error;
        } finally {
          if (isCurrent()) update();
        }
      }
    });
  }

  function changeTraining() {
    const selected = $("trainingMode").value;
    return action(async () => {
      if (selected === training) return;
      const {settings, profiles} = current.config;
      const preset = drafts.get(selected) || {
        profiles: catalog.profiles.map(item => selected === "regional" ? catalog.regional[item.id] || item : item),
        activities: catalog.settings.activities
      };
      const config = {settings: {...settings, activities: preset.activities}, profiles: preset.profiles};
      const candidate = definition ? sequence.replay(current.kernel, config, current.profile, definition)
        : current.reconfigured(config);
      const info = candidate.describe();
      if (pair.handles.length === 2) pair.validateNames(info.morphMatrix.rows.map(row => row.name));
      drafts.set(training, {profiles, activities: settings.activities});
      training = selected;
      current = candidate;
      mount(true);
      await player.apply(current);
      return "Программа пересчитана для выбранного варианта.";
    }).finally(() => { $("trainingMode").value = training; });
  }

  function bindPair() {
    $("trainingMode").addEventListener("change", changeTraining);
    $("profile").addEventListener("change", async () => {
      const selected = $("profile").value;
      await action(async () => {
        if (selected === current.profile) return;
        const candidate = definition ? sequence.replay(current.kernel, current.config, selected, definition)
          : current.forAppend();
        if (!definition) candidate.setProfile(selected);
        await pair.close();
        current = candidate;
        mount();
        return "Профиль выбран.";
      });
      $("profile").value = current.profile;
    });
    $("model").addEventListener("change", () => action(async () => {
      await pair.close();
      clearMeasurement();
      return "Модель выбрана.";
    }, {allowInvalid: true}));
    click("open", async () => {
      clearMeasurement();
      await player.open(current);
      return "Слева исходная форма, справа результат.";
    });
    click("close", async () => {
      clearMeasurement();
      await pair.close();
      return "Пара закрыта.";
    }, {allowInvalid: true});
    const cameras = {front: {yaw: 0}, side: {yaw: 90}, back: {yaw: 180}, torso: {zoom: 2, pan: [0, -24]}, align: {}};
    for (const [id, pose] of Object.entries(cameras)) {
      click(id, async () => {
        await pair.frame("yaw" in pose ? {...pose, pitch: 0, zoom: 1.55, pan: [0, 0]} : pose);
        return "Камеры выровнены.";
      }, {allowInvalid: true});
    }
    click("geometry", async () => {
      measurement = await pair.measure();
      measurement.previewMode = definition ? "sequence" : "actual";
      measurement.previewState = current.result.state.slice();
      const sum = key => measurement.shapes.reduce((n, shape) => n + shape[key], 0);
      const maximum = Math.max(0, ...measurement.shapes.map(shape => shape.maxDisplacement));
      $("measurement").textContent = "Изменено вершин " + sum("changed") + " / " + sum("vertices") +
        ". Максимальное смещение " + maximum.toFixed(6) + " игровых единиц.";
      return "Геометрия измерена.";
    });
  }

  function bindSimulation() {
    $("nutritionMode").addEventListener("change", () => { studio.hints(); editor.schedule(); });
    for (const id of ["survivalSample", "survivalHunger", "survivalThreshold"]) {
      $(id).addEventListener("input", () => form.dirty());
    }
    click("sequenceRun", async () => {
      message("sequenceStatus", "");
      const plan = form.definition(studio.survival());
      clearMeasurement();
      const result = await player.run(current, plan);
      if (!result) {
        message("sequenceStatus", "Остановлено. Восстановлена предыдущая форма.");
        return "Остановлено.";
      }
      current = result.simulation;
      definition = plan;
      form.modified = false;
      descriptor = current.describe();
      if (!result.changed) message("sequenceStatus", "При этих действиях форма не изменилась.");
      return "Симуляция завершена. Справа показан результат.";
    }, {simulation: true});
  }

  async function prepareJSON(filename, value) {
    const text = files.downloadText(value, host.exportLimits?.maxBytes);
    $("report").value = text;
    if (!host.capabilities.includes("exports.prepare") ||
        (host.exportLimits?.maxBytes && new TextEncoder().encode(text).length > host.exportLimits.maxBytes)) {
      studio.selectTab("matrix");
      $("files").open = $("textExport").open = true;
      $("report").focus();
      $("report").select();
      const notice = "Скопируйте JSON из текстового поля. Загрузка через MorphBench недоступна для этого файла.";
      message("fileStatus", notice);
      return notice;
    }
    const response = await sdk.request("exports.prepare", {filename, format: "json", text});
    if (!response?.prepared) throw new Error("Хост не подтвердил экспорт.");
    return "Файл " + filename + " готов. Нажмите «Скачать» в MorphBench.";
  }
  function bindFiles() {
    click("exportMatrix", async () => {
      const count = await files.exportMatrix(sdk, host, current);
      return "ZIP готов. Внутри settings.json и профили (" + count + "). Нажмите «Скачать» в MorphBench.";
    }, {file: true});
    click("exportSettings", () => prepareJSON("settings.json", current.config.settings), {file: true});
    click("exportBodyProfile", () => {
      const profile = current.config.profiles.find(item => item.id === $("exportProfile").value);
      return prepareJSON(files.filename(profile.id), profile);
    }, {file: true});
    click("exportConfig", () => prepareJSON("EarnYourShape-configuration.json", current.config), {file: true});
    click("export", async () => {
      const data = files.report(current, definition, measurement, pair, catalog.source, $("model").value);
      const text = await prepareJSON("EarnYourShape-workbench.json", data);
      if (form.modified) message("sequenceStatus", "Сохранён прошлый результат. Изменённый список ещё не запускался.");
      return text;
    });
    $("importFile").addEventListener("change", () => action(async () => {
      const source = $("importFile").files[0];
      $("importFile").value = "";
      if (!source) return;
      if (source.size > 4194304) throw new Error("Файл превышает 4 МиБ.");
      const next = files.read(JSON.parse(await source.text()), current, definition);
      const keep = next.simulation.profile === current.profile;
      const info = next.simulation.describe();
      if (keep && pair.handles.length === 2) pair.validateNames(info.morphMatrix.rows.map(row => row.name));
      else if (pair.handles.length) await pair.close();
      current = next.simulation;
      training = info.muscleParents ? "regional" : "standard";
      definition = next.definition;
      mount(keep);
      if (!next.keep) {
        if (definition) {
          form.replace(definition.steps, definition.cycles ?? 1);
          studio.sampleFields(definition.survival);
        } else if (current.scenario.steps.length) form.replace([]);
        else form.dirty();
        message("sequenceStatus", "");
      }
      await player.apply(current);
      return "Файл проверен и загружен.";
    }, {allowInvalid: true, file: true}));
  }

  try {
    const kernel = await Kernel.create(global.LivingPhysiqueModule);
    current = new Simulation(kernel, {settings: catalog.settings, profiles: catalog.profiles}, "himbo");
    host = await sdk.connect();
    const required = ["models.list", "previews.create", "previews.close", "previews.morphs.get", "previews.morphs.set",
      "previews.link", "previews.view.get", "previews.view.set", "previews.geometry", "previews.scene.get"];
    const missing = required.filter(name => !host.capabilities.includes(name));
    if (missing.length) throw new Error("В MorphBench недоступны методы " + missing.join(", "));
    pair = new PreviewPair(sdk, host.capabilities);
    pair.onCameraError = error => message("status", "Не удалось связать камеры. " + error.message, true);
    models = await sdk.request("models.list");
    if (host.capabilities.includes("scene.get")) scene = await sdk.request("scene.get");
    form = new global.LivingPhysiqueActionList(studio.activityName, changed);
    player = new global.LivingPhysiquePlayer(pair, form);
    editor = setupEditor();
    $("source").textContent = "Ревизия ядра редактора · " + (catalog.source.revision?.slice(0, 12) || "локальная сборка");
    mount();
    form.replace(sequence.example, 30);
    studio.init();
    bindSimulation();
    bindPair();
    bindFiles();
    update();
    message("status", "C++ → WebAssembly готово.");
  } catch (error) {
    message("status", error.message, true);
    for (const control of document.querySelectorAll("button, select, input")) control.disabled = true;
  } finally {
    document.body.classList.remove("loading");
    document.body.removeAttribute("aria-busy");
  }
})(globalThis);
