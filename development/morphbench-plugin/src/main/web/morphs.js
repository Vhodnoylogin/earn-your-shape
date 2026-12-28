/* Shared JSON and name handling. Match SKEE's ASCII folding, preserving the author's spelling. */
(function (global) {
  "use strict";

  const copy = value => JSON.parse(JSON.stringify(value));
  const identity = name => name.replace(/[A-Z]/g, ch => ch.toLowerCase());

  function byIdentity(names) {
    if (!Array.isArray(names)) throw new Error("Некорректный список морфов TRI.");
    const index = new Map();
    for (const name of names) {
      if (typeof name !== "string" || !name) throw new Error("Некорректное имя морфа TRI.");
      const key = identity(name);
      if (index.has(key)) throw new Error("Неоднозначные имена морфов: " + index.get(key) + " / " + name);
      index.set(key, name);
    }
    return index;
  }

  const api = { copy, identity, byIdentity };
  global.LivingPhysiqueMorphs = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
