/* One cancellable animation at a time. The controller commits the new
 * simulation only after the host confirms the exact final pair. */
;(function (global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const playback = global.LivingPhysiquePlayback;
  const sequence = global.LivingPhysiqueSequence;
  const {fmt} = global.LivingPhysiqueStudio;
  const initialView = {yaw: 0, pitch: 0, zoom: 1.55, pan: [0, 0]};

  class Player {
    constructor(pair, form) {
      this.pair = pair;
      this.form = form;
      $("stop").addEventListener("click", () => this.controller?.abort());
      $("finish").addEventListener("click", () => { this.skip = true; });
    }
    async apply(sim, pose, isCurrent = () => true) {
      if (!this.pair.handles.length) return;
      this.pair.validateNames(sim.describe().morphMatrix.rows.map(row => row.name));
      const applied = await this.pair.apply(sim.result.morphs, isCurrent);
      if (applied && isCurrent()) await this.pair.frame(pose);
    }
    async open(sim) {
      if (!$("model").value) throw new Error("Выберите модель с подходящими морфами TRI.");
      await this.pair.open($("model").value, sim.describe().morphMatrix.rows.map(row => row.name));
      await this.apply(sim, initialView);
    }
    playing(active) {
      $("running").hidden = $("transport").hidden = !active;
      $("sequenceRun").hidden = active;
      if (active) {
        $("sequenceStatus").textContent = "";
        $("clock").textContent = "";
        $("currentStep").textContent = "Расчёт…";
        $("progress").value = 0;
        $("stop").focus({preventScroll: true});
      } else {
        this.form.highlight(-1);
        this.controller = null;
      }
    }
    async run(previous, plan) {
      this.controller = new AbortController();
      const {signal} = this.controller;
      this.skip = false;
      this.playing(true);
      let changed = false;
      try {
        const batch = sequence.prepare(previous.kernel, previous.config, previous.profile, plan);
        const origin = batch.simulation.result.morphs;
        const {simulation, track} = await playback.calculate(batch, signal, progress => {
          $("currentStep").textContent = "Расчёт · " + Math.floor(progress * 100) + " %";
        });
        const pair = this.pair;
        const opening = !pair.handles.length;
        if (opening) {
          if (!$("model").value) throw new Error("Выберите модель с TRI для симуляции.");
          $("currentStep").textContent = "Загрузка моделей…";
          await pair.open($("model").value, simulation.describe().morphMatrix.rows.map(row => row.name));
        }
        changed = true;
        signal.throwIfAborted();
        await pair.apply(origin);
        await pair.frame(opening ? initialView : {});
        $("pairTools").hidden = false;
        $("open").hidden = true;
        $("close").hidden = false;
        $("pairState").textContent = "До  /  Сейчас";
        const draw = await pair.beginMotion();
        const cycles = plan.cycles ?? 1;
        let lastRow = -1, lastPass = -1;
        const display = async (point, progress) => {
          const {index, pass, day, morphs} = point;
          if (index !== lastRow || pass !== lastPass) {
            lastRow = index;
            lastPass = pass;
            this.form.highlight(index);
            const row = this.form.rows.children[index];
            const action = row.querySelector("select").selectedOptions[0].text;
            $("currentStep").textContent = (cycles > 1 ? (pass + 1) + "/" + cycles + " · " : "") +
              (index + 1) + ". " + action;
          }
          $("progress").value = progress;
          $("clock").textContent = "День " + fmt(day);
          await draw(morphs);
        };
        await playback.play(track, display, signal, {skip: () => this.skip});
        $("currentStep").textContent = "Завершение…";
        $("progress").value = 1;
        await this.apply(simulation);
        signal.throwIfAborted();
        return {simulation, changed: track.changed};
      } catch (error) {
        if (changed && this.pair.handles.length === 2) await this.apply(previous);
        if (error.name === "AbortError") return null;
        throw error;
      } finally {
        this.playing(false);
      }
    }
  }
  global.LivingPhysiquePlayer = Player;
})(globalThis);
