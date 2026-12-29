/* Configuration transport and persistent form controls. C++ validates every draft. */
(function (global) {
  "use strict";
  const { copy } = global.LivingPhysiqueMorphs || require("./morphs.js");
  const { writer, sparse } = global.LivingPhysiqueProfile || require("./editor/profile.js");

  const fields = global.LivingPhysiqueFields || require("./editor/fields.js");

  class ConfigEditor {
    constructor(options) {
      this.options = options;
      this.bindings = [];
      this.revision = 0;
      this.queue = Promise.resolve();
      this.timer = null;
      this.valid = true;
    }
    input(parent, key, label, value, set, options = {}) {
      const input = document.createElement("input");
      input.type = options.text ? "text" : "number";
      input.value = String(value);
      input.dataset.setting = key;
      input.setAttribute("aria-label", label);
      input.className = "config-input";
      input.step = "any";
      if (options.min !== undefined) input.min = options.min;
      if (options.max !== undefined) input.max = options.max;
      const wrap = document.createElement("label");
      wrap.className = "editor-cell";
      if (options.caption) {
        const caption = document.createElement("span");
        caption.textContent = options.caption;
        wrap.append(caption);
      }
      wrap.append(input);
      parent.append(wrap);
      this.bindings.push({ input, set, text: options.text });
      input.addEventListener("input", () => this.schedule());
      return input;
    }
    mount(simulation, descriptor, labels, activities, unitsLabels) {
      clearTimeout(this.timer);
      ++this.revision;
      this.settledRevision = this.revision;
      this.bindings = [];
      this.valid = true;
      const $ = id => document.getElementById(id);
      this.profileIndex = simulation.config.profiles.findIndex(p => p.id === simulation.profile);
      this.perUnit = new Map();
      this.inherited = [];
      this.columnCount = descriptor.regionOrder.length;
      this.captions = [labels, activities, unitsLabels];
      this.profile = simulation.config.profiles[this.profileIndex];
      $("muscleHint").hidden = !descriptor.muscleParents;
      const supportedProfiles = simulation.config.profiles.filter(profile => profile.supported);
      for (const field of ["maleProfile", "femaleProfile"]) {
        const select = $(field);
        select.replaceChildren(
          ...supportedProfiles.map(profile => new Option(profile.id.toUpperCase(), profile.id))
        );
        select.value = simulation.config.settings[field];
        this.bindings.push({
          input: select,
          text: true,
          set: (config, value) => {
            config.settings[field] = value;
          },
        });
        select.onchange = () => this.schedule();
      }
      fields.activities(this, descriptor, labels, activities, unitsLabels);
      fields.morphs(this, descriptor, labels);
      fields.rules(this, descriptor, labels);
      this.updateDerived(descriptor);
      this.message("Настройки проверены.");
    }
    updateDerived(descriptor) {
      const outputs = this.perUnit;
      const activities = new Map(descriptor.activityMatrix.rows.map(rule => [rule.activity, rule]));
      for (const {field, name, index} of this.inherited) {
        const value = activities.get(name)?.weights[index];
        if (field.dataset.inherited === "true" && value !== undefined) field.value = String(value);
      }
      for (const rule of descriptor.activityMatrix.rows)
        rule.perUnit.forEach((value, index) => {
          const out = outputs.get(rule.activity + "." + descriptor.regionOrder[index]);
          if (out) out.textContent = Number(value.toPrecision(6)) + " / ед.";
        });
      document.getElementById("rulesSummary").textContent =
        "Лимит на область за день · " + descriptor.rules.dailyLimit + "   /   Дней без спада · " + descriptor.rules.graceDays;
    }
    message(text, error = false) {
      const node = document.getElementById("editorStatus");
      node.textContent = text;
      node.dataset.pending = String(this.revision !== this.settledRevision);
      node.classList.toggle("error", error);
      node.dataset.valid = String(!error);
    }
    draft() {
      const config = copy(this.options.simulation().config);
      const profile = writer(config.profiles[this.profileIndex]);
      for (const binding of this.bindings) {
        const raw = binding.input.value;
        const value = binding.text ? raw : Number(raw);
        if (!binding.text && (!raw.trim() || !Number.isFinite(value)))
          throw new Error("Введите конечное число: " + binding.input.getAttribute("aria-label"));
        binding.set(config, value, profile);
      }
      for (const item of config.profiles) sparse(item);
      config.settings.nutrition.mode = document.getElementById("nutritionMode").value;
      return config;
    }
    schedule() {
      ++this.revision;
      clearTimeout(this.timer);
      this.options.pending?.();
      this.message("Проверка настроек…");
      this.timer = setTimeout(() => this.enqueue(), 180);
    }
    enqueue() {
      clearTimeout(this.timer);
      if (this.running || this.revision === this.settledRevision) return this.queue;
      this.running = true;
      this.queue = (async () => {
        try {
          while (this.revision !== this.settledRevision) {
            const revision = this.revision;
            try {
              const config = this.draft();
              await this.options.validate(config, () => revision === this.revision);
              if (revision !== this.revision) continue;
              this.valid = true;
              this.settledRevision = revision;
              const simulation = this.options.simulation();
              const info = simulation.describe();
              if (this.columnCount === info.regionOrder.length) this.updateDerived(info);
              else this.mount(simulation, info, ...this.captions);
              this.message("Настройки применены.");
            } catch (error) {
              if (revision !== this.revision) continue;
              this.valid = !!error.configurationAccepted;
              this.settledRevision = revision;
              this.message(
                error.configurationAccepted
                  ? "Настройки применены. Ошибка предпросмотра — " + error.message
                  : error.message,
                true
              );
            }
          }
        } finally {
          this.running = false;
        }
      })();
      return this.queue;
    }
    async flush() {
      await this.enqueue();
      await this.queue;
      return this.valid;
    }
  }
  global.LivingPhysiqueEditor = { ConfigEditor };
  if (typeof module === "object" && module.exports) module.exports = { ConfigEditor };
})(globalThis);
