/* Geometry is sampled from the owning Morphbench host. Never edit shape buffers. */
;(function(global) {
  "use strict";

  function displacement(shape) {
    const current = shape.vertices, base = shape.baseVertices;
    if (!Array.isArray(current) || !Array.isArray(base) ||
        current.length !== base.length || current.length % 3) {
      throw new Error("Геометрия не содержит сравнимых вершин.");
    }
    let maxSquared = 0, sum = 0, changed = 0;
    for (let i = 0; i < current.length; i += 3) {
      let squared = 0;
      for (let j = 0; j < 3; j++) {
        if (!Number.isFinite(current[i+j]) || !Number.isFinite(base[i+j])) {
          throw new Error("Некорректная геометрия.");
        }
        squared += (current[i+j] - base[i+j]) ** 2;
      }
      if (squared > 1e-16) changed++;
      maxSquared = Math.max(maxSquared, squared);
      sum += squared;
    }
    if (!Number.isFinite(sum)) throw new Error("Некорректная геометрия.");
    const vertices = current.length / 3;
    return {name:shape.name,vertices,changed,maxDisplacement:Math.sqrt(maxSquared),
      rmsDisplacement:vertices ? Math.sqrt(sum/vertices) : 0};
  }

  // SDK v1 implementations predating snapshots expose shapes individually.
  async function readShapes(sdk, preview) {
    const scene = await sdk.request("previews.scene.get", {preview});
    const shapes = [];
    for (const {name,visible} of scene.shapes) {
      const geometry = await sdk.request("previews.geometry", {preview,shape:name});
      shapes.push({...geometry,name,visible});
    }
    return shapes;
  }

  async function snapshot(sdk, handles, resource, revision, includeBase) {
    const request = {previews:handles.slice(),include:["view","morphs","geometry"],includeBase};
    if (revision !== null) request.inputRevision = revision;
    const result = await sdk.request("previews.snapshot", request);
    const invalid = () => { throw new Error("Morphbench не подтвердил согласованный снимок пары."); };
    if (!Number.isSafeInteger(result?.revision) || result.revision < 0 ||
        (revision !== null && result.inputRevision !== revision) ||
        !Array.isArray(result.previews) || result.previews.length !== 2) invalid();
    for (const [i, row] of result.previews.entries()) {
      if (row?.preview !== handles[i] || row.name !== resource ||
          row.revision !== result.revision || (revision !== null && row.inputRevision !== revision) ||
          !row.view || !Array.isArray(row.shapes) || !row.shapes.length) invalid();
      const names = new Set();
      for (const shape of row.shapes) {
        if (!shape?.name || names.has(shape.name) || typeof shape.visible !== "boolean" ||
            shape.space !== "model" || !Number.isSafeInteger(shape.vertexCount) || shape.vertexCount < 0 ||
            !Array.isArray(shape.vertices) || shape.vertices.length !== 3*shape.vertexCount ||
            (includeBase && shape.baseVertices?.length !== shape.vertices.length)) invalid();
        names.add(shape.name);
      }
    }
    return result;
  }

  const api = {readShapes, displacement, snapshot};
  global.LivingPhysiqueGeometry = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
