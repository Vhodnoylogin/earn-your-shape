/* Own exactly two previews and serialize operations against their current generation. */
(function (global) {
  "use strict";
  const { copy: clone, identity, byIdentity } = global.LivingPhysiqueMorphs || require("../morphs.js");
  const geometryApi = global.LivingPhysiqueGeometry || require("./geometry.js");
  const framing = global.LivingPhysiqueFraming || require("./framing.js");
  const Catalog = global.LivingPhysiquePreviewCatalog || require("./catalog.js");

  const PairedCamera = global.LivingPhysiqueCamera || require("./camera.js");

  class PreviewPair {
    #catalogs = [];
    get names() {
      return this.#catalogs.map(catalog => catalog.names);
    }

    constructor(sdk, capabilities = []) {
      this.batch = capabilities.includes("previews.morphs.batch");
      this.canSnapshot = capabilities.includes("previews.snapshot");
      this.inputRevision = 0;
      this.paired = false;
      this.sdk = sdk;
      this.camera = new PairedCamera(this);
      this.handles = [];
      this.epoch = 0;
      this.queue = Promise.resolve();
      this.applied = null;
      this.resource = null;
    }
    serialize(operation) {
      const next = this.queue.then(operation);
      this.queue = next.catch(() => {});
      return next;
    }
    async closeOwned() {
      const failed = [];
      for (const preview of this.handles) {
        try {
          await this.sdk.request("previews.close", { preview });
        } catch (error) {
          failed.push(preview);
        }
      }
      this.handles = failed;
      this.#catalogs = [];
      this.paired = false;
      this.camera.reset();
      this.applied = null;
      this.resource = null;
      if (failed.length)
        throw new Error("Не удалось закрыть принадлежащие плагину модели. Повторите закрытие.");
    }
    close() {
      ++this.epoch;
      return this.serialize(() => this.closeOwned());
    }
    open(name, morphNames) {
      const epoch = ++this.epoch;
      return this.serialize(async () => {
        await this.closeOwned();
        const requested = byIdentity(morphNames);
        try {
          for (let i = 0; i < 2; i++) {
            const created = await this.sdk.request("previews.create", { name });
            if (
              typeof created?.preview !== "string" ||
              !created.preview.trim() ||
              this.handles.includes(created.preview)
            ) {
              throw new Error("Morphbench не выдал отдельный идентификатор модели.");
            }
            this.handles.push(created.preview);
            if (epoch !== this.epoch) throw new Error("Открытие отменено.");
            const vector = await this.sdk.request("previews.morphs.get", { preview: created.preview });
            const catalog = new Catalog(vector.names);
            Catalog.check(requested, [catalog]);
            this.#catalogs.push(catalog);
          }
          await this.sdk.request("previews.link", {
            previews: this.handles.slice(),
            properties: ["orientation"],
          });
          if (epoch !== this.epoch) throw new Error("Открытие отменено.");
          this.resource = name;
          return this.handles.slice();
        } catch (error) {
          try {
            await this.closeOwned();
          } catch (cleanup) {
            throw new Error(error.message + " " + cleanup.message);
          }
          throw error;
        }
      });
    }
    validateNames(morphNames) {
      if (this.handles.length !== 2 || this.#catalogs.length !== 2) throw new Error("Откройте пару моделей.");
      Catalog.check(byIdentity(morphNames), this.#catalogs);
      // External callers receive a detached map, never the cached binding.
      return new Map(this.#catalogs[1].aliases);
    }
    async writePair(reference, result, epoch) {
      const inputRevision = ++this.inputRevision;
      const updates = [reference, result].map((values, i) => ({ preview: this.handles[i], values }));
      const reply = await this.sdk.request("previews.morphs.batch", { inputRevision, updates });
      if (epoch !== this.epoch) throw new Error("Модель была закрыта во время применения.");
      if (reply?.revision !== inputRevision || !Array.isArray(reply.updates) || reply.updates.length !== 2)
        throw new Error("Morphbench не подтвердил ревизию пары.");
      for (const [i, { preview, values }] of updates.entries()) {
        const confirmed = reply.updates[i];
        if (confirmed?.preview !== preview) throw new Error("Morphbench не подтвердил порядок моделей.");
        this.#catalogs[i].verify(preview, confirmed, values);
      }
    }
    apply(values, isCurrent = () => true) {
      const epoch = this.epoch,
        detached = clone(values);
      return this.serialize(async () => {
        if (!isCurrent()) return false;
        if (epoch !== this.epoch || this.handles.length !== 2 || this.#catalogs.length !== 2)
          throw new Error("Откройте пару моделей.");
        const requested = byIdentity(Object.keys(detached));
        Catalog.check(requested, this.#catalogs);
        const result = this.#catalogs[1],
          resolved = Object.create(null);
        for (const [key, name] of requested) {
          const value = detached[name];
          if (!Number.isFinite(value)) throw new Error("Некорректный морф: " + name);
          resolved[result.aliases.get(key)] = value;
        }
        // The host patches sliders. Clear outputs removed from the applied profile.
        for (const name of Object.keys(this.applied || {})) {
          const actual = result.aliases.get(identity(name));
          if (!Object.hasOwn(resolved, actual)) resolved[actual] = 0;
        }
        const preview = this.handles[1];
        try {
          const snapshot = await this.sdk.request("previews.morphs.get", { preview });
          if (epoch !== this.epoch) throw new Error("Модель была закрыта во время применения.");
          if (!isCurrent()) return false;
          const before = { ...result.values(snapshot, preview) };
          // Batch replaces both complete maps. Preserve unrelated sliders on each side.
          if (this.batch) {
            const left = this.handles[0];
            const baseline = await this.sdk.request("previews.morphs.get", { preview: left });
            if (epoch !== this.epoch) throw new Error("Модель была закрыта во время чтения.");
            if (!isCurrent()) return false;
            const reference = { ...this.#catalogs[0].values(baseline, left) };
            await this.writePair(reference, { ...before, ...resolved }, epoch);
            if (!isCurrent()) {
              await this.writePair(reference, before, epoch);
              return false;
            }
          } else {
            const reply = await this.sdk.request("previews.morphs.set", { preview, values: resolved });
            if (epoch !== this.epoch) throw new Error("Модель была закрыта во время применения.");
            result.verify(preview, reply, { ...before, ...resolved });
            if (!isCurrent()) {
              // Keep the last confirmed form while the editor validates its newer draft.
              const previous = Object.create(null);
              for (const name of Object.keys(resolved))
                previous[name] = Object.hasOwn(before, name) ? before[name] : 0;
              const restored = await this.sdk.request("previews.morphs.set", { preview, values: previous });
              if (epoch !== this.epoch) throw new Error("Модель была закрыта во время применения.");
              result.verify(preview, restored, before);
              return false;
            }
          }
        } catch (error) {
          this.applied = null;
          try {
            await this.closeOwned();
          } catch (cleanup) {
            throw new Error(error.message + " " + cleanup.message);
          }
          throw error;
        }
        this.camera.reset();
        this.applied = detached;
        this.paired = this.batch;
        return true;
      });
    }
    // The left model stays fixed. An endpoint batch re-establishes a shared
    // revision after playback has changed the right side alone.
    async beginMotion() {
      const epoch = this.epoch;
      const preview = this.handles[1];
      const catalog = this.#catalogs[1];
      this.validateNames(Object.keys(this.applied || {}));
      const atRest = await this.serialize(async () => {
        if (epoch !== this.epoch || !this.applied) throw new Error("Сначала примените исходную форму.");
        const reply = await this.sdk.request("previews.morphs.get", { preview });
        if (epoch !== this.epoch) throw new Error("Пара была закрыта.");
        return { ...catalog.values(reply, preview) };
      });
      let previous = this.applied;
      this.camera.reset();
      return values => this.serialize(async () => {
        if (epoch !== this.epoch || this.handles[1] !== preview || previous !== this.applied)
          throw new Error("Пара изменилась во время симуляции.");
        const patch = Object.create(null);
        for (const name of new Set([...Object.keys(previous), ...Object.keys(values)])) {
          const value = values[name] ?? 0;
          if (!Number.isFinite(value)) throw new Error("Некорректный морф: " + name);
          const actual = catalog.aliases.get(identity(name));
          if (!actual) throw new Error("Морф отсутствует в TRI: " + name);
          if (value !== (previous[name] ?? 0)) patch[actual] = value;
        }
        if (!Object.keys(patch).length) return;
        try {
          const reply = await this.sdk.request("previews.morphs.set", { preview, values: patch });
          if (epoch !== this.epoch) throw new Error("Пара была закрыта.");
          Object.assign(atRest, patch);
          catalog.verify(preview, reply, atRest);
          previous = this.applied = { ...values };
          this.paired = false;
        } catch (error) {
          // An incomplete acknowledgement leaves an unknown partial map.
          try {
            await this.closeOwned();
          } catch (cleanup) {
            throw new Error(error.message + " " + cleanup.message);
          }
          throw error;
        }
      });
    }
    async snapshot(epoch, includeBase) {
      if (!this.canSnapshot) return null;
      const revision = this.batch && this.applied && this.paired ? this.inputRevision : null;
      const result = await geometryApi.snapshot(this.sdk, this.handles, this.resource, revision, includeBase);
      if (epoch !== this.epoch) throw new Error("Модель закрыта во время измерения.");
      for (const [index, row] of result.previews.entries()) {
        this.#catalogs[index].values(row.morphs, this.handles[index]);
      }
      return result;
    }
    frame(options = {}) {
      const epoch = this.epoch;
      return this.serialize(async () => {
        if (epoch !== this.epoch || this.handles.length !== 2) throw new Error("Откройте пару моделей.");
        const snapshot = await this.snapshot(epoch, false);
        const referenceView =
          snapshot?.previews[0].view ??
          (await this.sdk.request("previews.view.get", { preview: this.handles[0] })).state;
        const yaw = options.yaw ?? referenceView.yaw,
          pitch = options.pitch ?? referenceView.pitch,
          zoom = options.zoom ?? referenceView.zoom,
          pan = options.pan ?? referenceView.pan;
        if (referenceView.focus || referenceView.colliders)
          throw new Error("Для выравнивания отключите фокус и коллизии в предпросмотре.");
        const frames = [], surfaces = [];
        for (const [index, preview] of this.handles.entries()) {
          const row = snapshot?.previews[index];
          const view =
            row?.view ??
            (index ? (await this.sdk.request("previews.view.get", { preview })).state : referenceView);
          if (view.focus || view.colliders)
            throw new Error("Для выравнивания отключите фокус и коллизии в предпросмотре.");
          const shapes = row?.shapes ?? (await geometryApi.readShapes(this.sdk, preview));
          surfaces.push(shapes);
          frames.push(framing.geometryFrame(shapes, yaw, pitch));
        }
        this.camera.reset();
        for (let i = 0; i < this.handles.length; i++) {
          if (epoch !== this.epoch) throw new Error("Модель закрыта во время выравнивания.");
          await this.sdk.request("previews.view.set", {
            preview: this.handles[i],
            yaw,
            pitch,
            ...framing.normalizedCamera(frames[i], frames[0], zoom, pan),
          });
        }
        if (epoch !== this.epoch) throw new Error("Модель закрыта во время выравнивания.");
        this.camera.bind(surfaces, frames, yaw, pitch);
        return { reference: frames[0], yaw, pitch, zoom, pan: pan.slice() };
      });
    }
    measure() {
      const epoch = this.epoch;
      return this.serialize(async () => {
        if (this.handles.length !== 2 || !this.applied) throw new Error("Сначала примените форму к модели.");
        const snapshot = await this.snapshot(epoch, true),
          row = snapshot?.previews[1];
        const preview = this.handles[1],
          before = row?.morphs ?? (await this.sdk.request("previews.morphs.get", { preview }));
        const geometry = row?.shapes ?? (await geometryApi.readShapes(this.sdk, preview));
        const shapes = geometry.map(geometryApi.displacement);
        const after = row?.morphs ?? (await this.sdk.request("previews.morphs.get", { preview }));
        if (epoch !== this.epoch || JSON.stringify(before.values) !== JSON.stringify(after.values))
          throw new Error("Модель изменилась во время измерения. Повторите.");
        return {
          resource: this.resource,
          epoch,
          ...(snapshot ? { revision: snapshot.revision, inputRevision: snapshot.inputRevision } : {}),
          space: "model",
          units: "game units",
          method: "Morphbench browser TRI current minus NIF rest; quantized deltas",
          morphs: after.values,
          shapes,
        };
      });
    }
  }

  global.LivingPhysiquePreviewPair = PreviewPair;
  if (typeof module === "object" && module.exports) module.exports = PreviewPair;
})(globalThis);
