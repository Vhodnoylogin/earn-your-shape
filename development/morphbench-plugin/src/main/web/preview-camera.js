/* MorphBench auto-fits each preview independently. Equal raw zoom would
 * conceal growth. Keep the orientation link native and compensate zoom/pan
 * in world units using the same detached geometry as the framing buttons. */
;(function(global) {
  "use strict";
  const framing = global.LivingPhysiqueFraming ||
    (typeof module === "object" && module.exports && require("./preview-framing.js"));
  const near = (x, y) => Number.isFinite(x) && Number.isFinite(y) && Math.abs(x - y) <= 1e-8;
  function matches(a, b) {
    return near(a?.zoom, b?.zoom) && near(a?.pan?.[0], b?.pan?.[0]) && near(a?.pan?.[1], b?.pan?.[1]);
  }

  class PairedCamera {
    constructor(pair) {
      this.pair = pair;
      this.reset();
      if (typeof pair.sdk.on === "function") {
        pair.sdk.on("previews.view.changed", event => this.changed(event));
      }
    }
    reset() {
      this.cache = null;
      this.pending = null;
    }
    bind(shapes, frames, yaw, pitch) {
      if (typeof this.pair.sdk.on !== "function") return;
      this.cache = {epoch: this.pair.epoch, frames, shapes, yaw, pitch, revisions: [0, 0], echo: [null, null]};
    }
    changed(event) {
      const cache = this.cache;
      if (!cache || cache.epoch !== this.pair.epoch || !event || event.preview !== event.source) return;
      const from = this.pair.handles.indexOf(event.preview);
      if (from < 0 || !Number.isSafeInteger(event.revision) || event.revision <= cache.revisions[from]) return;
      cache.revisions[from] = event.revision;
      const view = event.state;
      if (!view || ![view.yaw, view.pitch, view.zoom, view.pan?.[0], view.pan?.[1]].every(Number.isFinite) ||
          view.zoom <= 0 || view.focus || view.colliders) return;
      if (matches(cache.echo[from], view) && near(view.yaw, cache.yaw) && near(view.pitch, cache.pitch)) {
        cache.echo[from] = null;
        return;
      }
      cache.echo[from] = null;
      const queued = this.pending;
      this.pending = {from, view};
      if (queued) return;
      // One queued gesture per pair. A later gesture replaces any unsent one.
      this.pair.serialize(async () => {
        if (this.cache !== cache || cache.epoch !== this.pair.epoch) return;
        const gesture = this.pending;
        this.pending = null;
        await this.mirror(cache, gesture);
      }).catch(error => {
        if (this.cache !== cache || cache.epoch !== this.pair.epoch) return;
        this.reset();
        this.pair.onCameraError?.(error);
      });
    }
    async mirror(cache, {from, view}) {
      const to = 1 - from;
      if (view.yaw !== cache.yaw || view.pitch !== cache.pitch) {
        cache.frames = cache.shapes.map(shapes => framing.geometryFrame(shapes, view.yaw, view.pitch));
        cache.yaw = view.yaw;
        cache.pitch = view.pitch;
      }
      const target = framing.normalizedCamera(cache.frames[to], cache.frames[from], view.zoom, view.pan);
      // SDK v1 stores pan in single precision (addon_set_view). Match the
      // exact representable value so a rounded acknowledgement is not a drag.
      target.pan = target.pan.map(Math.fround);
      cache.echo[to] = target;
      const preview = this.pair.handles[to];
      const reply = await this.pair.sdk.request("previews.view.set", {preview, ...target});
      if (!matches(reply?.state, target)) throw new Error("MorphBench не подтвердил масштаб и сдвиг камеры.");
    }
  }

  global.LivingPhysiqueCamera = PairedCamera;
  if (typeof module === "object" && module.exports) module.exports = PairedCamera;
})(globalThis);
