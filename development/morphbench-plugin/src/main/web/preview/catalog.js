/* A preview's TRI catalogue is valid only while the matching handle is open. */
(function (global) {
  "use strict";
  const { byIdentity } = global.LivingPhysiqueMorphs || require("../morphs.js");

  class Catalog {
    constructor(names) {
      this.aliases = byIdentity(names);
      this.names = Object.freeze(names.slice());
      this.exactNames = new Set(names);
    }

    static check(requested, catalogs) {
      const missing = [];
      for (const [key, spelling] of requested) {
        if (catalogs.some(catalog => !catalog.aliases.has(key))) missing.push(spelling);
      }
      if (missing.length) throw new Error("В выбранной TRI нет морфов: " + missing.join(", "));
    }

    values(reply, preview) {
      // A host can omit zero sliders. It must still confirm the complete
      // ordered list of names, even when a cached catalogue exists.
      const values = reply?.values;
      if (
        !values ||
        typeof values !== "object" ||
        ![Object.prototype, null].includes(Object.getPrototypeOf(values)) ||
        (Object.hasOwn(reply, "preview") && reply.preview !== preview) ||
        !Array.isArray(reply.names) ||
        reply.names.length !== this.names.length ||
        this.names.some((name, index) => name !== reply.names[index])
      ) {
        throw new Error("Morphbench не подтвердил модель и имена морфов.");
      }
      for (const [name, value] of Object.entries(values)) {
        if (!this.exactNames.has(name) || !Number.isFinite(value))
          throw new Error("Некорректный ответ Morphbench: " + name);
      }
      return values;
    }

    verify(preview, reply, expected) {
      const actual = this.values(reply, preview);
      for (const name of this.names) {
        const observed = Object.hasOwn(actual, name) ? actual[name] : 0;
        const requested = Object.hasOwn(expected, name) ? expected[name] : 0;
        if (observed !== requested) throw new Error("Morphbench не подтвердил значение морфа: " + name);
      }
    }
  }

  global.LivingPhysiquePreviewCatalog = Catalog;
  if (typeof module === "object" && module.exports) module.exports = Catalog;
})(globalThis);
