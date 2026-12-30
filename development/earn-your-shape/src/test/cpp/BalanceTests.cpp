#include "mcm/Balance.hpp"
#include "scheduling/Deferred.hpp"
#include "serialization/State.hpp"
#include "simulation/Simulation.hpp"
#include "support/Checks.hpp"
#include <cmath>

int main() {
    using namespace lp;
    using lp::test::check;
    using namespace std::chrono_literals;
    Balance b;
    check(!b.set(-1,4) && !b.set(10,100) && !b.set(1,-1) && !b.set(0,201), "invalid choices");
    check(b.set(-1,0) && b.set(Balance::player,200) && b.set(Balance::npc,0), "custom");
    auto saved = b.values();
    check(b.set(-1,2) && b.values()[0] == 150, "fast");
    Balance restored;
    check(restored.decode(b.encode()) && restored.preset == 2 && restored.set(-1,3) &&
          restored.values() == saved, "custom recall");
    auto corrupt = b.encode();
    corrupt[1] = 255;
    check(!restored.decode(corrupt) && !restored.decode({}) && restored.values() == saved, "invalid save");
    Rules player, npc;
    player.gain = {0.1,0.2,0,0.3,0.4,0.5};
    const auto original = player.gain;
    NutritionRules food{NutritionMode::standalone};
    restored.apply(player, food, true);
    restored.apply(npc, food, false);
    check(player.gain == original && npc.gain[0] == 0 && npc.decay[5] == 0, "actor scales and ratios");
    check(restored.set(Balance::grace,50) && restored.set(Balance::cap,0), "limits");
    restored.apply(npc, food, false);
    check(npc.graceDays == 0.5 && npc.dailyLimit == 0, "limit values");
    auto start = initialState(1);
    check(std::abs(feedNutrition({},0,3,food).reserve - 0.5/14) < 1e-12, "storage");
    check(std::abs(advanceNutrition({},1,food).reserve + 0.5/14) < 1e-12, "depletion");
    food.depletion = 0;
    food.energy = 0;
    food.influence = 0;
    start.nutrition.reserve = -1;
    check(expendNutrition({},1,5,food).reserve == 0, "free exercise");
    DeferredCommand command;
    command.kind = CommandKind::activity;
    command.day = 2;
    command.nutrition = food;
    command.units = 1;
    command.activity.weights[0] = 1;
    Deferred frozen({.calculationPaused = true});
    check(frozen.addActor(playerActorId,start) && frozen.enqueue(playerActorId,command), "admission");
    DeferredCheckpoint checkpoint;
    check(decodeDeferred(encodeDeferred(frozen.snapshot()),checkpoint), "checkpoint");
    check(checkpoint.actors.front().pending.front().nutrition == food, "pending rules");
    Deferred live;
    check(live.restore(checkpoint) && live.waitIdle(5s) &&
        live.state(playerActorId)->state.regions[0].condition > 0, "gain with hunger disabled");
    restored = {};
    check(restored.values() == Balance::identity && restored.custom == Balance::identity, "reset");
}
