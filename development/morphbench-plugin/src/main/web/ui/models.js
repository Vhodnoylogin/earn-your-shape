/* Choose a suggestion, never treat a NIF path as proof of TRI compatibility.
 * PreviewPair.open reads and validates the actual sliders on both previews. */
;(function (global) {
  "use strict";

  const path = name => String(name || "").replaceAll("\\", "/").toLowerCase();
  const body = /^(female|male)body(?:_([01]))?\.nif$/i;
  const families = {himbo: /himbo/i, "3ba": /3ba|3bbb/i, bhunp: /bhunp/i, cbbe: /cbbe/i};

  function classify(name) {
    const file = name.split("/").at(-1);
    const parts = file.match(body);
    if (!parts) return null;
    if (parts[1].toLowerCase() === "male") return "himbo";
    // Packs can say "CBBE 3BA" or contain both a male and a female body.
    return ["bhunp", "3ba", "cbbe"].find(key => families[key].test(name)) || "female";
  }

  function choices(entries, profile, scene) {
    const activeNif = path(scene?.summary?.nif);
    const available = entries.filter(entry => entry.tri && entry.name);
    const buckets = [[], [], []];
    let preferred = "", high = -1;
    for (const entry of available) {
      const name = entry.name;
      const normalized = path(name);
      const parts = normalized.split("/").at(-1).match(body);
      const family = classify(normalized);
      const matches = family === profile || (profile === "cbbe" && family === "female");
      const bucket = matches ? 0 : family ? 1 : 2;
      const inView = activeNif && (path(entry.nif) === activeNif || normalized === activeNif);
      const rank = (inView ? 100 : 0) + (family === profile ? 5 : 0) + (parts?.[2] === "1" ? 1 : 0);
      if (matches && rank > high) {
        high = rank;
        preferred = name;
      }
      const dirs = name.split(/[\\/]/);
      const file = dirs.pop();
      const pack = dirs[0] && dirs[0].toLowerCase() !== "meshes" ? dirs[0] : "";
      const label = [file, pack].filter(Boolean).join(" · ");
      buckets[bucket].push({name, label});
    }
    // Similar packs often contain copies under different character folders.
    const seen = new Map();
    for (const row of buckets.flat()) seen.set(row.label, (seen.get(row.label) || 0) + 1);
    for (const row of buckets.flat()) {
      if (seen.get(row.label) > 1) {
        const dirs = row.name.split(/[\\/]/);
        row.label = dirs.pop() + " · " + dirs.join("/");
      }
    }
    return {buckets, preferred};
  }

  function mount(select, entries, profile, scene, keep = "") {
    const {buckets, preferred} = choices(entries, profile, scene);
    const titles = ["Для профиля " + profile.toUpperCase(), "Остальные тела", "Другие модели с TRI"];
    select.replaceChildren(new Option(buckets.some(group => group.length)
      ? "Выберите модель с TRI" : "Нет моделей с TRI", ""));
    for (const [index, group] of buckets.entries()) {
      if (!group.length) continue;
      const section = document.createElement("optgroup");
      section.label = titles[index];
      for (const row of group) {
        const option = new Option(row.label, row.name);
        option.title = row.name;
        section.append(option);
      }
      select.append(section);
    }
    select.value = keep && entries.some(row => row.name === keep && row.tri) ? keep : preferred;
    select.title = select.value;
  }

  global.LivingPhysiqueModels = {choices, mount};
  if (typeof module === "object" && module.exports) module.exports = global.LivingPhysiqueModels;
})(globalThis);
