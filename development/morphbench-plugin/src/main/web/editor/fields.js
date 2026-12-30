/* Bind DOM fields to draft values. Each table is assembled before replacing its previous rows. */
(function (global) {
  "use strict";
  const { copy } = global.LivingPhysiqueMorphs || require("../morphs.js");
  const $ = id => document.getElementById(id);
  const cell = (row, heading = false) => {
    const td = document.createElement(heading ? "th" : "td");
    if (heading) td.scope = "row";
    row.append(td);
    return td;
  };
  const head = (target, titles) => {
    const row = document.createElement("tr");
    for (const title of titles) {
      const th = document.createElement("th");
      th.scope = "col";
      th.textContent = title;
      row.append(th);
    }
    $(target).replaceChildren(row);
  };
  function activityWeight(editor, cell, rule, name, index, parent, labels) {
    const title = rule.activity + " → " + (labels[name] || name);
    const field = editor.input(cell, "activity." + rule.activity + "." + name, title + " — вес",
      rule.weights[index], (config, value) => {
        const entry = config.settings.activities[rule.activity];
        if (!parent) entry.regions[name] = value;
        else if (field.dataset.inherited !== "true") (entry.muscles ??= {})[name] = value;
        else if (entry.muscles) {
          delete entry.muscles[name];
          if (!Object.keys(entry.muscles).length) delete entry.muscles;
        }
      }, { min: 0, max: 1 });
    if (!parent) return;
    // Keep implicit weights implicit. The C++ activity definition owns their
    // response to changes of the parent, including per-exercise scaling.
    const reset = document.createElement("button");
    reset.className = "muscle-reset secondary";
    reset.type = "button";
    reset.textContent = "Авто";
    reset.title = "Вернуть вес от области «" + (labels[parent] || parent) + "» для этого действия";
    reset.setAttribute("aria-label", reset.title + " · " + title);
    const follow = value => {
      field.dataset.inherited = String(value);
      reset.disabled = value;
    };
    const entry = editor.options.simulation().config.settings.activities[rule.activity];
    follow(!Object.hasOwn(entry.muscles || {}, name));
    field.addEventListener("input", () => follow(false));
    reset.addEventListener("click", () => {
      follow(true);
      field.value = "0";
      editor.schedule();
    });
    cell.append(reset);
    editor.inherited.push({field, name: rule.activity, index});
  }
  function primary(descriptor) {
    return descriptor.regionOrder.filter(name => !Object.hasOwn(descriptor.muscleParents || {}, name));
  }
  function activities(editor, descriptor, labels, activities, unitsLabels) {
    const order = descriptor.regionOrder;
    head("activityHead", [
      "Действие / единица",
      "Масштаб",
      "Расход питания / ед.",
      ...order.map(name => labels[name] || name),
    ]);
    const rows = document.createDocumentFragment();
    for (const rule of descriptor.activityMatrix.rows) {
      const row = document.createElement("tr");
      row.dataset.activity = rule.activity;
      cell(row, true).textContent =
        (Object.hasOwn(activities, rule.activity) ? activities[rule.activity] : rule.activity) +
        " / " +
        (unitsLabels[rule.unit] || "единица");
      editor.input(
        cell(row),
        "activity." + rule.activity + ".scale",
        rule.activity + " — масштаб",
        rule.scale,
        (config, value) => {
          config.settings.activities[rule.activity].scale = value;
        },
        { min: 0, max: 100 }
      );
      editor.input(
        cell(row),
        "activity." + rule.activity + ".energyPerUnit",
        rule.activity + " — расход порций за единицу",
        rule.energyPerUnit || 0,
        (config, value) => {
          config.settings.activities[rule.activity].energyPerUnit = value;
        },
        { min: 0, max: 1000 }
      );
      order.forEach((name, index) => {
        const td = cell(row);
        activityWeight(editor, td, rule, name, index, descriptor.muscleParents?.[name], labels);
        const out = document.createElement("small");
        out.dataset.perUnit = rule.activity + "." + name;
        editor.perUnit.set(out.dataset.perUnit, out);
        out.textContent = rule.perUnit[index] + " / ед.";
        td.append(out);
      });
      rows.append(row);
    }
    $("activityMatrix").replaceChildren(rows);
  }
  function morphs(editor, descriptor, labels) {
    const order = editor.profile.schema === 2 ? descriptor.regionOrder : primary(descriptor);
    head("morphHead", [
      "Морф",
      ...order.map(name => labels[name] || name),
      "Питание + / −",
      "Минимум / максимум",
    ]);
    const rows = document.createDocumentFragment();
    descriptor.morphMatrix.rows.forEach(rule => {
      const row = document.createElement("tr");
      row.dataset.morph = rule.name;
      cell(row, true).textContent = rule.name;
      const edit = (td, key, label, value, set, caption) =>
        editor.input(td, key, label, value, (_config, value, profile) => set(profile, value), { caption });
      order.forEach((name, index) => {
        const td = cell(row);
        for (const branch of ["above", "below"])
          edit(
            td,
            "morph." + rule.name + "." + branch + "." + name,
            rule.name + " — " + labels[name] + " — " + (branch === "above" ? "развитие +1" : "потеря −1"),
            rule[branch][index],
            (profile, value) => profile.coefficient(rule.name, "athletic", branch, name, value),
            branch === "above" ? "+1" : "−1"
          );
      });
      const nutrition = cell(row);
      for (const [branch, caption] of [
        ["nutritionAbove", "+1"],
        ["nutritionBelow", "−1"],
      ])
        edit(
          nutrition,
          "morph." + rule.name + "." + branch,
          rule.name + " — питание " + caption,
          rule[branch] || 0,
          (profile, value) =>
            profile.coefficient(
              rule.name,
              "nutrition",
              branch === "nutritionAbove" ? "above" : "below",
              "reserve",
              value
            ),
          caption
        );
      const bounds = cell(row);
      for (const [branch, caption] of [
        ["minimum", "min"],
        ["maximum", "max"],
      ])
        edit(
          bounds,
          "morph." + rule.name + "." + branch,
          rule.name + " — " + caption,
          rule[branch],
          (profile, value) => {
            profile.output(rule.name)[branch] = value;
          },
          caption
        );
      rows.append(row);
    });
    $("morphMatrix").replaceChildren(rows);
  }
  function rules(editor, descriptor, labels) {
    const order = primary(descriptor);
    const rows = document.createDocumentFragment();
    order.forEach((name, index) => {
      const row = document.createElement("tr");
      cell(row, true).textContent = labels[name];
      for (const key of ["gain", "decay"])
        editor.input(
          cell(row),
          "rules." + key + "." + name,
          labels[name] + " — " + key,
          descriptor.rules[key][index],
          (config, value) => {
            config.settings.rules[key][name] = value;
          },
          { min: 0 }
        );
      rows.append(row);
    });
    $("rules").replaceChildren(rows);
    $("globalRules").replaceChildren();
    for (const [key, label] of [
      ["graceDays", "Сохранение формы, игровых суток"],
      ["dailyLimit", "Дневной лимит нагрузки / область"],
    ])
      editor.input(
        $("globalRules"),
        "rules." + key,
        label,
        descriptor.rules[key],
        (config, value) => {
          config.settings.rules[key] = value;
        },
        { min: 0, caption: label }
      );
    const nutrition = descriptor.nutrition;
    $("nutritionMode").value = nutrition.mode;
    $("nutritionRules").replaceChildren();
    for (const [key, label] of [
      ["basalPerDay", "Базовый расход / день"],
      ["reserveDays", "Дней до предела запаса"],
      ["foodPortion", "Питательность одной порции"],
      ["maxMeal", "Максимум порций за приём"],
    ])
      editor.input(
        $("nutritionRules"),
        "nutrition." + key,
        label,
        nutrition[key],
        (config, value) => {
          config.settings.nutrition ??= copy(nutrition);
          config.settings.nutrition[key] = value;
        },
        { min: 0, caption: label }
      );
  }

  const api = { activities, morphs, rules };
  global.LivingPhysiqueFields = api;
  if (typeof module === "object" && module.exports) module.exports = api;
})(globalThis);
