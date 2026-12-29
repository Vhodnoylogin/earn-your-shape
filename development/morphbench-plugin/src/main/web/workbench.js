/* UI/transport ownership only. All simulation, morph evaluation and state codecs are C++. */
(function (global) {
  "use strict";
  const { copy: clone } = global.LivingPhysiqueMorphs || require("./morphs.js");
  const PreviewPair = global.LivingPhysiquePreviewPair || require("./preview/pair.js");
  const encoder = new TextEncoder();
  const decoder = new TextDecoder("utf-8", { fatal: true });

  class Kernel {
    constructor(module) {
      this.module = module;
    }
    static async create(factory) {
      return new Kernel(await factory({ printErr: text => console.error(text) }));
    }
    request(value) {
      const bytes = encoder.encode(JSON.stringify(value));
      if (bytes.length > 1048576) throw new Error("Запрос превышает 1 МиБ.");
      const m = this.module,
        pointer = m._malloc(bytes.length + 1);
      if (!pointer) throw new Error("Недостаточно памяти WebAssembly.");
      try {
        m.HEAPU8.set(bytes, pointer);
        m.HEAPU8[pointer + bytes.length] = 0;
        const response = m._lp_request(pointer, bytes.length),
          size = m._lp_response_size();
        if (
          !Number.isInteger(response) ||
          response <= 0 ||
          !Number.isInteger(size) ||
          size <= 0 ||
          size > 4194304 ||
          response + size > m.HEAPU8.length
        )
          throw new Error("Некорректный ответ C++-ядра.");
        const result = JSON.parse(decoder.decode(m.HEAPU8.subarray(response, response + size)));
        if (!result.ok) throw new Error(result.error || "C++ отклонил запрос.");
        return result;
      } finally {
        m._free(pointer);
      }
    }
  }
  const validKeys = (item, allowed) => Object.keys(item).every(key => allowed.includes(key));
  const validStep = step =>
    step &&
    ["activity", "advance", "feed"].includes(step.op) &&
    validKeys(step, ["op", "day", "activity", "units", "portions", "survival"]);

  class Simulation {
    static get maxSteps() {
      return 2048;
    }

    constructor(kernel, config, profile, origin = { op: "initial", day: 0 }) {
      if (
        !origin ||
        !["initial", "decode"].includes(origin.op) ||
        !validKeys(origin, ["op", "day", "state", "survival"]) ||
        (origin.op === "decode" && !origin.state)
      )
        throw new Error("Некорректное начало сохранённого сценария.");
      this.kernel = kernel;
      this.config = clone(config);
      this.profile = profile;
      this.trace = [];
      this.scenario = { origin: clone(origin), steps: [] };
      this.result = this.call(origin.op, origin);
      this.record(origin.op === "decode" ? "import" : "initial", origin);
    }
    call(op, extra = {}) {
      return this.kernel.request({
        schema: 1,
        op,
        config: this.config,
        profile: this.profile,
        state: this.result?.state,
        ...extra,
      });
    }
    describe() {
      return this.call("describe");
    }
    record(op, extra = {}, fromDay = this.result.day) {
      const event = {
        op,
        fromDay,
        toDay: this.result.day,
        day: this.result.day,
        conditions: Object.fromEntries(Object.entries(this.result.regions).map(([k, v]) => [k, v.condition])),
      };
      if (extra.activity !== undefined) event.activity = extra.activity;
      if (extra.units !== undefined) event.units = extra.units;
      if (extra.portions !== undefined) event.portions = extra.portions;
      if (extra.survival !== undefined) event.survival = clone(extra.survival);
      if (this.result.nutrition) event.nutrition = clone(this.result.nutrition);
      this.trace.push(event);
      if (this.trace.length > Simulation.maxSteps) this.trace.shift();
    }
    accept(op, extra, candidate) {
      const fromDay = this.result.day;
      this.result = candidate;
      if (op === "initial") {
        this.trace = [];
        this.scenario = {origin: {op: "initial", ...clone(extra)}, steps: []};
      } else this.scenario.steps.push({op, ...clone(extra)});
      this.record(op, extra, fromDay);
      return candidate;
    }
    act(op, extra = {}) {
      if (op !== "initial" && this.scenario.steps.length >= Simulation.maxSteps) throw new Error("Сценарий достиг 2048 шагов.");
      return this.accept(op, extra, this.call(op, extra));
    }
    *groups(steps) {
      if (this.scenario.steps.length + steps.length > Simulation.maxSteps) throw new Error("Сценарий превышает 2048 шагов.");
      for (let i = 0; i < steps.length; i += 16) {
        const group = steps.slice(i, i + 16);
        const {results} = this.call("sequence", {steps: group});
        if (results?.length !== group.length) throw new Error("Ядро вернуло неполную последовательность.");
        for (const [j, {op, ...args}] of group.entries()) this.accept(op, args, results[j]);
        yield results;
      }
    }
    replay(steps) {
      // The iterator also lets interactive callers yield between groups.
      for (const _ of this.groups(steps)) { /* consumed */ }
      return this;
    }
    static replay(kernel, config, profile, scenario) {
      const next = new Simulation(kernel, config, profile, scenario.origin);
      return next.replay(scenario.steps);
    }

    reconfigured(config, profile = this.profile) {
      return Simulation.replay(this.kernel, config, profile, this.scenario);
    }
    forAppend() {
      // An import can shorten the trace. A profile switch can add an extra row.
      // Rebuild those histories exactly as a change of rules would.
      const first = this.trace[0];
      if (
        this.trace.length !== this.scenario.steps.length + 1 ||
        first.op !== (this.scenario.origin.op === "decode" ? "import" : "initial") ||
        first.fromDay !== first.day
      )
        return this.reconfigured(this.config);
      // Only the stateless transport is shared. Changes stay private until the UI commits.
      const { kernel, config, profile, trace, scenario, result } = this;
      return Object.assign(
        Object.create(Simulation.prototype),
        { kernel },
        clone({ config, profile, trace, scenario, result })
      );
    }
    setProfile(profile) {
      const survival = this.scenario.steps.at(-1)?.survival || this.scenario.origin.survival;
      // An inactive profile can turn individual muscles on for this preview.
      // Replay before replacing the current state to recover the original split.
      const different = !!this.describe().muscleParents !== !!this.call("describe", { profile }).muscleParents;
      const next = different ? this.reconfigured(this.config, profile) : this;
      const candidate = next.call("evaluate", { profile, ...(survival ? { survival } : {}) });
      if (different) this.trace = next.trace;
      this.profile = profile;
      this.result = candidate;
      this.record("profile");
    }
    static fromReport(kernel, defaultProfile, data) {
      const config = data.config || data,
        profile = data.profile || defaultProfile;
      const { scenario, state } = data;
      let next;
      if (scenario) {
        if (
          !state ||
          !scenario.origin ||
          !Array.isArray(scenario.steps) ||
          scenario.steps.length > Simulation.maxSteps ||
          !scenario.steps.every(validStep)
        )
          throw new Error("Некорректный сохранённый сценарий.");
        const decoded = kernel.request({ schema: 1, op: "decode", config, profile, state });
        next = Simulation.replay(kernel, config, profile, scenario);
        if (JSON.stringify(next.result.state) !== JSON.stringify(decoded.state))
          throw new Error("Сценарий не соответствует сохранённому состоянию.");
      } else {
        next = new Simulation(kernel, config, profile, state ? { op: "decode", state } : undefined);
        // Older saves can migrate during decode. Future edits must use the canonical bytes.
        if (state) next.scenario.origin.state = next.result.state.slice();
      }
      next.trace = [];
      next.record("import");
      return next;
    }

    import(data) {
      Object.assign(this, Simulation.fromReport(this.kernel, this.profile, data));
    }
    snapshot(source) {
      return {
        schema: 1,
        kind: "living-physique-workbench",
        source,
        config: clone(this.config),
        profile: this.profile,
        state: this.result.state.slice(),
        result: clone(this.result),
        trace: clone(this.trace),
        scenario: clone(this.scenario),
      };
    }
  }
  const api = { Kernel, Simulation, PreviewPair };
  global.LivingPhysiqueWorkbench = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
