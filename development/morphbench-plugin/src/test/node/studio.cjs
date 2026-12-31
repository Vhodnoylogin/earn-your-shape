/* Exercise the UI planner and catalogue from the actual built plugin. */
"use strict";
const path = require("node:path");
const assert = require("node:assert/strict");

module.exports = async function studio({plugin, kernel, config, test, both, check, equal}) {
  const {choices} = require(path.join(plugin, "ui/models.js"));
  const daily = require(path.join(plugin, "ui/program.js"));
  const queue = require(path.join(plugin, "sequence.js"));
  const survival = {available: false, enabled: false, hunger: 0, wellFedThreshold: 0.2};
  const profile = "himbo";
  const plan = {activity: "swim", units: 600, days: 30, food: 5, rest: 0, survival};
  const fed = structuredClone(config);
  fed.settings.nutrition.mode = "standalone";

  await test("body suggestions respect profile, active NIF and TRI", async () => {
    const files = [
      "BHUNP/1stpersonfemalehands_0.nif", "HIMBO/feet.nif", "HIMBO/malebody_1.nif",
      "Other/malebody_0.nif", "CBBE 3BA/femalebody_1.nif", "BHUNP/femalebody_0.nif",
      "CBBE/femalebody_1.nif", "Missing/malebody_1.nif", "Armor/cuirass.nif"
    ];
    const entries = files.map((name, i) => ({name, nif: "models/" + name, tri: i === 7 ? null : "morph.tri"}));
    for (const [id, index] of Object.entries({himbo: 2, "3ba": 4, bhunp: 5, cbbe: 6})) {
      const result = choices(entries, id);
      equal(result.preferred, files[index], "Suggest the selected family");
      equal(result.buckets.flat().length, files.length - 1, "Keep other TRIs for manual selection");
    }
    const scene = {summary: {nif: "MODELS\\other\\malebody_0.nif"}};
    equal(choices(entries, profile, scene).preferred, files[3], "Current weight variant wins");
    equal(choices(entries, "3ba", scene).preferred, files[4], "Ignore mismatched active model");
    equal(choices(entries.slice(0, 2), profile).preferred, "", "Do not suggest hands or feet");
    equal(choices(entries, "custom").preferred, "", "No guess for custom profiles");
  });

  await test("weighted food and drinks use matching native and WASM portions", async () => {
    const request = {schema: 1, config: fed, profile, survival, day: 0};
    const {state} = (await both({...request, op: "initial"})).n;
    for (const [kind, quantity, portions] of [["mealWeight", .1, Math.sqrt(.2)],
      ["drinkWeight", .5, .3], ["mealWeight", 2, 2]]) {
      const [operation] = queue.operationsFor({kind, quantity}, new Map(), 1);
      const measured = (await both({...request, state, ...operation})).n;
      const expected = (await both({...request, state, op: "feed", portions})).n;
      assert.deepEqual(measured.nutrition, expected.nutrition);
    }
  });

  await test("daily and no-training plans match individual native operations", async () => {
    for (const input of [plan, {...plan, units: 0}, {...plan, units: 0, food: 0, rest: 1.25}]) {
      const projected = daily.replay(kernel, fed, profile, input);
      const request = {schema: 1, config: fed, profile, survival};
      let result = (await both({...request, op: "initial", day: 0})).n;
      for (let day = 1; day <= input.days; ++day) {
        const action = input.units ? {op: "activity", activity: "swim", units: 600} : {op: "advance"};
        result = (await both({...request, ...action, day, state: result.state})).n;
        if (input.food) result = (await both({...request, op: "feed", portions: input.food, day, state: result.state})).n;
      }
      if (input.rest) {
        result = (await both({...request, op: "advance", day: input.days + input.rest, state: result.state})).n;
      }
      equal(projected.result.state, result.state, "Daily planner matches the native state");
      if (!input.units) {
        check(projected.scenario.steps.every(step => step.op !== "activity"), "Idle plans skip activity");
        check(Object.values(projected.result.regions).every(row => row.condition <= 0), "Food alone cannot train");
      }
      check(input.food ? result.nutrition.reserve > 0 : result.nutrition.reserve < 0, "Reserve follows food");
    }
    const empty = daily.replay(kernel, fed, profile, {...plan, days: 0});
    equal(empty.scenario.steps.length, 0, "Zero days leave the initial state alone");
    const split = daily.replay(kernel, fed, profile, {...plan, days: 1, units: 0, food: 9.5});
    equal(split.scenario.steps.map(step => step.portions ?? step.op), ["advance", 8, 1.5], "Meals respect maxMeal");
    assert.throws(() => daily.replay(kernel, fed, profile, {...plan, food: 10000}), /2048/);
    assert.throws(() => daily.normalize({...plan, days: 1.5}));
    assert.throws(() => daily.normalize({...plan, units: -1}));
  });

  await test("fast travel shares the game's clock, walking matrix and mounted exclusion", async () => {
    for (const rate of [0, 25, 50, 100]) {
      const options = structuredClone(fed);
      options.settings.travelInactivityPercent = rate;
      const request = {schema: 1, config: options, profile, survival};
      const initial = (await both({...request, op: "initial", day: 0})).n;
      const describe = (await both({...request, op: "describe"})).n;
      equal(describe.travelInactivityOptions, [0, 25, 50, 100], "Travel menu options");
      equal(describe.travelInactivityPercent, rate, "Configured travel rate");
      const states = [];
      for (const mounted of [false, true]) {
        const steps = [{kind: "travel", quantity: 48 * 60, mounted}];
        const planned = queue.replay(kernel, options, profile, {steps, survival});
        const direct = (await both({...request, op: "travel", day: 2, state: initial.state, mounted})).n;
        equal(planned.result.state, direct.state, "Travel replay and native state");
        equal(planned.trace.at(-1).mounted, mounted, "Report records riding");
        equal(direct.effects.travel.walkingSeconds, mounted ? 0 : 360, "Capped travel workload");
        states.push(direct);
      }
      equal(states[0].nutrition, states[1].nutrition, "Mounted and walking share elapsed hunger");
      equal(states[0].regions.arms, states[1].regions.arms, "No arm training");
      check(states[0].regions.legs.condition > states[1].regions.legs.condition, "Walking benefits legs");
    }
    for (const mounted of [null, undefined, 1, "false"]) {
      assert.throws(() => queue.prepare(kernel, config, profile, {
        steps: [{kind: "travel", quantity: 60, mounted}], survival
      }), /способ/);
    }
  });

  await test("repeated queue respects seconds, game pauses and the operation limit", async () => {
    const steps = [
      {kind: "wait", quantity: 1440},
      {kind: "activity", activity: "swim", quantity: 600, unit: "seconds"}
    ];
    const repeated = queue.replay(kernel, config, profile, {steps, cycles: 30, survival});
    equal(repeated.result.day, 30, "Only pauses advance game time");
    equal(repeated.scenario.steps.length, 60, "Expanded the two-step cycle");
    const once = queue.replay(kernel, config, profile, {steps, survival});
    equal(once.result.day, 1, "Older reports without cycles run once");
    const minutes = queue.replay(kernel, config, profile, {
      steps: [steps[0], {...steps[1], quantity: 10, unit: "minutes"}], survival
    });
    equal(minutes.result.state, once.result.state, "Seconds and minutes agree");
    for (const cycles of [0, 0.5, 1025]) assert.throws(() => queue.replay(kernel, config, profile, {steps, cycles, survival}), /2048/);
    assert.throws(() => queue.replay(kernel, fed, profile, {
      steps: [{kind: "food", quantity: 1025}], cycles: 2, survival
    }), /2048/);
  });
};
