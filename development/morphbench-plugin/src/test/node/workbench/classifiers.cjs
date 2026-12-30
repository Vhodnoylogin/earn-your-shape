"use strict";
const { equal, test } = require("../support/checks.cjs");

module.exports = async function classifiers({ both }) {
  await test("movement and combat classifiers are the native C++ functions", async () => {
    const sample = {
      seconds: 1,
      distance: 100,
      sameSpace: true,
      paused: false,
      mounted: false,
      swimming: false,
      sprinting: false,
      sneaking: false,
      running: true,
      locomoting: true,
    };
    equal((await both({ schema: 1, op: "movement", sample, tickSeconds: 1 })).w.activity, "run", "Valid run");
    for (const changes of [
      { locomoting: false },
      { paused: true },
      { mounted: true },
      { sameSpace: false },
      { distance: 5000 },
      { distance: 0 },
      { seconds: 4 },
    ])
      equal(
        (await both({ schema: 1, op: "movement", sample: { ...sample, ...changes }, tickSeconds: 1 })).w
          .activity,
        "",
        "Excluded sample"
      );
    equal(
      (
        await both({
          schema: 1,
          op: "movement",
          sample: { ...sample, swimming: true, sprinting: true },
          tickSeconds: 1,
        })
      ).w.activity,
      "swim",
      "Swimming precedence"
    );
    for (const [flags, expected] of [
      [{ ranged: true, melee: false, unarmed: false, power: false, bash: true }, "melee"],
      [{ ranged: true, melee: false, unarmed: false, power: true, bash: false }, "archery"],
      [{ ranged: false, melee: false, unarmed: true, power: true, bash: false }, "powerAttack"],
      [{ ranged: false, melee: false, unarmed: false, power: false, bash: false }, ""],
    ])
      equal(
        (await both({ schema: 1, op: "combat", ...flags })).w.activity,
        expected,
        "Combat source classification"
      );
  });
};
