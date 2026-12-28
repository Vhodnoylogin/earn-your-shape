;(function(global) {
  "use strict";
  const $ = id => document.getElementById(id);
  const {plans, supports, trainDays, lastDay} = global.LivingPhysiqueTraining;
  const x = day => Number((day * 320 / lastDay).toFixed(3));
  const y = score => Number((52 - 47 * score).toFixed(3));
  const number = value => (value > 0 ? "+" : "") + value.toFixed(4).replace(".", ",");
  const distance = {archery: "выстрелов", block: "блоков", walk: "секунд", sneak: "секунд"};

  function rows(table, keys, study, label, read) {
    table.replaceChildren();
    for (const key of keys) {
      const tr = document.createElement("tr");
      const title = document.createElement("th");
      title.scope = "row";
      title.textContent = label(key);
      tr.append(title);
      study.programs.forEach((program, i) => {
        const td = document.createElement("td");
        td.textContent = number(read(program.days[study.day], key));
        if (study.activity === program.activity) td.className = i ? "ink-b" : "ink-a";
        tr.append(td);
      });
      table.append(tr);
    }
  }

  function plot(study) {
    const muscle = $("traceMuscle").value;
    const read = day => day.regions[muscle].condition;
    for (const [i, program] of study.programs.entries()) {
      const side = i === 0 ? "A" : "B";
      $("line" + side).setAttribute("points", program.days.map((day, n) => x(n) + "," + y(read(day))).join(" "));
      $("dot" + side).setAttribute("cx", x(study.day));
      $("dot" + side).setAttribute("cy", y(read(program.days[study.day])));
      $("value" + side).textContent = $("plan" + side).querySelector("span").textContent +
        " " + number(read(program.days[study.day]));
    }
    $("dayMarker").setAttribute("d", "M" + x(study.day) + " 0v104");
    $("trainingPlot").setAttribute("aria-label", $("traceMuscle").selectedOptions[0].textContent +
      ", день " + study.day + ". " + study.programs.map((p, i) =>
        $(i ? "planB" : "planA").querySelector("span").textContent + " " + number(read(p.days[study.day]))).join(". "));
  }

  class TrainingView {
    constructor(labels, activityName, change) {
      this.labels = labels;
      this.activityName = activityName;
      for (const area of Object.keys(plans)) {
        $(area + "Plan").onclick = () => {
          if (area !== this.study.area) change({activity: plans[area].exercises[0].activity, day: this.study.day});
        };
      }
      ["planA", "planB"].forEach((id, index) => {
        $(id).onclick = () => change({activity: this.study.programs[index].activity, day: this.study.day});
      });
      for (const button of $("trainingPanel").querySelectorAll("[data-day]")) {
        button.onclick = () => change({activity: this.study.activity, day: Number(button.dataset.day)});
      }
      $("trainingDay").oninput = event => change({activity: this.study.activity, day: event.target.valueAsNumber});
      const chart = $("trainingPlot");
      const pickDay = event => {
        const rect = chart.getBoundingClientRect();
        const day = Math.round(lastDay * Math.max(0, Math.min(1, (event.clientX - rect.left) / rect.width)));
        if (this.study && day !== this.study.day) change({activity: this.study.activity, day});
      };
      chart.onpointerdown = event => {
        if (!event.isPrimary || event.button !== 0 || $("trainingDay").disabled) return;
        chart.setPointerCapture(event.pointerId);
        pickDay(event);
      };
      chart.onpointermove = event => {
        if (chart.hasPointerCapture(event.pointerId) && !$("trainingDay").disabled) pickDay(event);
      };
      $("traceMuscle").onchange = () => plot(this.study);
    }

    render(study, config) {
      const {area, day, programs, activity, muscles, morphs} = study;
      const rebuild = this.study?.programs !== programs;
      this.study = study;
      for (const key of Object.keys(plans)) {
        const button = $(key + "Plan");
        button.setAttribute("aria-pressed", String(key === area));
        button.disabled = !supports(config, key);
      }
      programs.forEach((program, i) => {
        const button = $(i ? "planB" : "planA");
        const name = this.activityName(program.activity);
        button.setAttribute("aria-pressed", String(program.activity === activity));
        button.querySelector("span").textContent = name;
        button.querySelector("small").textContent = program.units + " " + distance[program.activity] + " в день";
        for (const th of $("trainingPanel").querySelectorAll(i ? "th.ink-b" : "th.ink-a")) th.textContent = name;
      });
      $("dayTitle").textContent = "День " + day;
      $("phase").textContent = !day ? "Исходная форма" : day <= trainDays
        ? "Тренировки" : "Отдых · " + (day - trainDays) + " из " + trainDays;
      $("trainingDay").value = day;
      $("trainingDay").setAttribute("aria-valuetext", $("dayTitle").textContent + ". " + $("phase").textContent);
      for (const button of $("trainingPanel").querySelectorAll("[data-day]")) {
        button.setAttribute("aria-pressed", String(Number(button.dataset.day) === day));
      }
      if (rebuild) {
        const menu = $("traceMuscle"), selected = menu.value;
        const options = [...muscles, area];
        menu.replaceChildren(...options.map(key => new Option(this.labels[key], key)));
        menu.value = options.includes(selected) ? selected : options[0];
      }
      plot(study);
      rows($("comparisonRows"), [area, ...muscles], study, key => this.labels[key], (d, k) => d.regions[k].condition);
      rows($("comparisonMorphs"), morphs, study, key => key, (d, k) => d.morphs[k]);
      $("studySliders").hidden = !morphs.length;
      const balanced = programs[0].days.every((d, i) =>
        Math.abs(d.regions[area].condition - programs[1].days[i].regions[area].condition) < 1e-10);
      const unbound = muscles.filter(name => !study.projected.includes(name));
      $("comparisonNote").textContent = !muscles.length
        ? "В этом профиле на форму влияет общая нагрузка области. Совпадающие кривые накладываются."
        : (balanced ? "Общая форма области совпадает в обеих программах. " : "В ваших настройках общая форма различается. ") +
          "Шкала от −1 до +1 показывает тренированность. Ноль соответствует старту." +
          (unbound.length ? " Без отдельной связи с морфами в этом профиле — " +
            unbound.map(key => this.labels[key].toLowerCase()).join(", ") + "." : "");
    }
  }
  global.LivingPhysiqueTrainingView = TrainingView;
})(globalThis);
