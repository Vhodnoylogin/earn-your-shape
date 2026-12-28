/* A writer belongs to one draft. Never keep references into an accepted profile. */
(function (global) {
  "use strict";
  const { identity } = global.LivingPhysiqueMorphs || require("../morphs.js");

  function writer(profile) {
    const layered = profile.schema === 2;
    const outputs = new Map((layered ? profile.outputs : profile.morphs).map(row => [identity(row.name), row]));
    const matrices = new Map();
    if (layered) {
      for (const layer of ["athletic", "nutrition"]) {
        const rows = profile.matrices[layer].rows;
        matrices.set(layer, new Map(rows.map(row => [identity(row.output), row])));
      }
    }

    function output(name) {
      const row = outputs.get(identity(name));
      if (!row) throw new Error("Unknown profile output: " + name);
      return row;
    }

    function coefficient(name, layer, branch, input, value) {
      if (!layered) {
        const row = output(name);
        if (layer === "nutrition") row[branch === "above" ? "nutritionAbove" : "nutritionBelow"] = value;
        else {
          row[branch] ??= {};
          row[branch][input] = value;
        }
        return;
      }
      const rows = matrices.get(layer);
      const key = identity(name);
      let row = rows.get(key);
      if (!row) {
        if (value === 0) return;
        row = { output: output(name).name };
        profile.matrices[layer].rows.push(row);
        rows.set(key, row);
      }
      if (value === 0) {
        if (row[branch]) delete row[branch][input];
      } else {
        row[branch] ??= {};
        row[branch][input] = value;
      }
    }

    return { output, coefficient };
  }

  function sparse(profile) {
    if (profile.schema !== 2) return;
    for (const layer of ["athletic", "nutrition"]) {
      const rows = profile.matrices[layer].rows;
      for (const row of rows)
        for (const branch of ["above", "below"]) {
          if (row[branch])
            for (const name of Object.keys(row[branch])) if (row[branch][name] === 0) delete row[branch][name];
          if (row[branch] && !Object.keys(row[branch]).length) delete row[branch];
        }
      profile.matrices[layer].rows = rows.filter(
        row => row.above || row.below || Object.hasOwn(row, "response")
      );
    }
  }

  const api = {
    writer,
    sparse,
  };
  global.LivingPhysiqueProfile = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
