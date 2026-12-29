#include "Cases.hpp"

namespace lp::test::observations {
void capturedFoodRules() {
    using namespace std::chrono_literals;
    const lp::NutritionRules survival{lp::NutritionMode::survival, 2, 8, 1.5, 4};
    const lp::NutritionRules standalone{lp::NutritionMode::standalone, 4, 5, 2.5, 6};
    const lp::NutritionRules off{lp::NutritionMode::off, 6, 10, 0.5, 2};
    const lp::SurvivalSample fed{true, true, 0.05, 0.08};
    const lp::SurvivalSample hungry{true, true, 0.145, 0.08};
    const lp::SurvivalSample unavailable{false, true, 0, 0.08};
    struct Case {
        lp::NutritionRules original, later;
        lp::SurvivalSample first, laterSample;
        double credit;
    };
    const Case cases[]{
        {survival, standalone, hungry, fed, 0},
        {survival, off, fed, hungry, 1.5 / 2 / 8},
        {standalone, survival, unavailable, hungry, 2.5 / 4 / 5},
    };
    auto meal = food();
    meal.actorOrigin = {lp::OriginState::eligible, 7, 0x13746};
    auto initial = lp::initialState(meal.day);
    initial.nutrition.reserve = 0.25;
    for (const auto& test : cases) {
        const auto reserveWithRestoredMode =
            lp::feedNutrition(initial.nutrition, meal.day, test.later.foodPortion, test.later, test.first).reserve;
        check(std::abs(reserveWithRestoredMode - (initial.nutrition.reserve + test.credit)) > 1e-6,
            "Fixture must distinguish the original meal rules from the restored mode");
        meal.foodRules = test.original;
        for (const bool preparedBeforeSave : {false, true}) {
            lp::Deferred simulation({.maxEventsPerActor = 1, .calculationPaused = true});
            lp::DeferredCommand earlier;
            earlier.day = meal.day;
            earlier.nutrition = test.original;
            earlier.sample = test.first;
            check(simulation.addActor(meal.actor, initial, true, 7) &&
                simulation.enqueue(meal.actor, earlier, 0ms), "Numerical queue pressure fixture");
            lp::ObservationInbox inbox;
            check(inbox.push(meal), "Capture raw meal under its original nutrition rules");
            auto expectedReceipt = meal;
            if (preparedBeforeSave) {
                check(!inbox.consumeFront([&](const auto&) {
                    auto command = earlier;
                    check(inbox.prepareFood(command) && command.nutrition == test.original &&
                        command.sample == test.first && command.kind == lp::CommandKind::food &&
                        command.units == test.original.foodPortion, "Prepare the meal before numerical refusal");
                    return simulation.enqueue(meal.actor, command, 0ms);
                }), "Full numerical queue must retain the prepared raw receipt");
                expectedReceipt.foodSample = test.first;
            }
            const auto inboxBytes = lp::encodeObservations(inbox.snapshot());
            lp::DeferredCheckpoint checkpoint;
            std::vector<lp::Observation> receipts;
            check(lp::decodeDeferred(lp::encodeDeferred(simulation.snapshot()), checkpoint) &&
                lp::decodeObservations(inboxBytes, receipts, lp::observationSchemaVersion) &&
                receipts == std::vector{expectedReceipt}, "Restore the original food context and optional preparation sample");
            check(!lp::decodeObservations(inboxBytes, receipts, 3) && receipts == std::vector{expectedReceipt},
                "SKSE LPIN version must identify the matching payload without replacing decoded observations");
            lp::ObservationInbox loaded;
            check(simulation.restore(checkpoint) && loaded.restore(receipts), "Restore both co-save queues");
            simulation.setCalculationPaused(false);
            check(simulation.waitIdle(5s), "Saved numerical prefix settles without consuming the raw meal");
            check(loaded.consumeFront([&](const auto& receipt) {
                auto command = earlier;
                command.day = receipt.day;
                command.nutrition = test.later;
                command.sample = preparedBeforeSave ? test.laterSample : test.first;
                check(loaded.prepareFood(command) && command.nutrition == test.original &&
                    command.sample == test.first && command.kind == lp::CommandKind::food &&
                    command.units == test.original.foodPortion && command.day == meal.day,
                    "Raw meal uses its captured coefficients and first real sample after restoring under a different mode");
                return simulation.enqueue(meal.actor, command, 0ms);
            }) && loaded.empty() && simulation.waitIdle(5s), "Restored raw meal commits once");
            const auto player = simulation.snapshot().actors.front();
            check(player.committedSequence == 2 && player.pending.empty() && player.state.day == meal.day &&
                player.observation == test.first &&
                std::abs(player.state.nutrition.reserve - (initial.nutrition.reserve + test.credit)) <= 1e-12,
                "Numerical replay preserves hungry, surplus and standalone food decisions despite a different restored mode");
        }
    }

    meal.foodRules = survival;
    const auto bytes = lp::encodeObservations(std::span{&meal, 1});
    const auto json = nlohmann::json::parse(std::string(bytes.begin() + 12, bytes.end() - 4));
    for (const auto& invalid : {nlohmann::json::object(), nlohmann::json::array({2, 2, 8, 1.5}),
            nlohmann::json::array({2, 2, 8, 1.5, 4, 0}), nlohmann::json::array({2.0, 2, 8, 1.5, 4}),
            nlohmann::json::array({-1, 2, 8, 1.5, 4}), nlohmann::json::array({4, 2, 8, 1.5, 4}),
            nlohmann::json::array({true, 2, 8, 1.5, 4}), nlohmann::json::array({2, true, 8, 1.5, 4}),
            nlohmann::json::array({2, 0, 8, 1.5, 4}), nlohmann::json::array({2, 2, 0, 1.5, 4}),
            nlohmann::json::array({2, 2, 8, 0, 4}), nlohmann::json::array({2, 2, 8, 1.5, 1})}) {
        auto bad = json;
        bad[0][13] = invalid;
        rejected(framed(bad.dump(), lp::observationSchemaVersion));
    }
    auto nonfood = activity();
    nonfood.foodRules = survival;
    check(!lp::valid(nonfood), "Only a food receipt may carry food rules");
    auto nonfoodWire = json;
    nonfoodWire[0][0] = 0;
    rejected(framed(nonfoodWire.dump(), lp::observationSchemaVersion));

    auto legacyJson = json;
    legacyJson[0].erase(legacyJson[0].begin() + 13);
    std::vector<lp::Observation> legacy;
    lp::ObservationInbox inbox;
    check(lp::decodeObservations(framed(legacyJson.dump(), 3), legacy, 3) &&
        !legacy.front().foodRules && inbox.restore(legacy), "Legacy LPIN3 carries no food rules");
    check(!inbox.consumeFront([&](const auto&) {
        lp::DeferredCommand command;
        command.nutrition = standalone;
        command.sample = hungry;
        check(inbox.prepareFood(command) && command.nutrition == standalone, "Legacy uses current rules on first preparation");
        return false;
    }), "Legacy first preparation can be refused by the numerical queue");
    check(inbox.consumeFront([&](const auto& receipt) {
        lp::DeferredCommand command;
        command.nutrition = off;
        command.sample = fed;
        return receipt.foodRules == standalone && inbox.prepareFood(command) && command.nutrition == standalone &&
            command.units == standalone.foodPortion && command.sample == hungry;
    }), "Legacy retries retain the first preparation rules and sample together");
}

void foodGateAndRefreshOrder() {
    using namespace std::chrono_literals;
    constexpr double mealDay = 10;
    const lp::NutritionRules rules{lp::NutritionMode::survival};
    const lp::SurvivalSample hungry{true, true, 0.8, 0.08};
    const lp::SurvivalSample fed{true, true, 0.05, 0.08};
    const lp::SurvivalSample disabled{true, false, 0.782, 0.08};
    const lp::ObservationOrigin human{lp::OriginState::eligible, 7, 0x13746};
    const auto boundary = [&](double day, const lp::SurvivalSample& sample) {
        lp::DeferredCommand command;
        command.day = day;
        command.nutrition = rules;
        command.sample = sample;
        return command;
    };
    const auto initial = lp::initialState(mealDay);
    auto meal = food();
    meal.actor = lp::playerActorId;
    meal.day = mealDay;
    meal.actorOrigin = human;
    meal.foodRules = rules;
    auto earlierHit = hit(meal.actor);
    earlierHit.day = 11;
    earlierHit.blocked = false;
    earlierHit.power = false;
    earlierHit.actorOrigin = human;
    struct Case { lp::SurvivalSample frozen; double refreshDay; bool earlierHit; };
    for (const auto& test : std::array{Case{hungry, 10, false}, Case{fed, 10, false},
                                     Case{hungry, 12, false}, Case{hungry, 12, true}}) {
        lp::Deferred simulation({.maxEventsPerActor = 2, .calculationPaused = true});
        const auto prefix = boundary(mealDay, test.frozen);
        check(simulation.addActor(meal.actor, initial, true, 7) && simulation.enqueue(meal.actor, prefix, 0ms) &&
            simulation.enqueue(meal.actor, prefix, 0ms), "Fill the numerical queue before food preparation");
        lp::ObservationInbox inbox;
        check(inbox.push(meal) && (!test.earlierHit || inbox.push(earlierHit)), "Keep the raw chronological food and hit receipts");
        check(!inbox.consumeFront([&](const auto&) {
            auto command = prefix;
            check(inbox.prepareFood(command) && command.sample == test.frozen &&
                !inbox.canRefreshFoodSurvival(command, prefix), "Freeze the first read without adding a duplicate sample");
            return simulation.enqueue(meal.actor, command, 0ms);
        }), "Numerical refusal retains the meal with its frozen sample");

        lp::DeferredCheckpoint checkpoint;
        std::vector<lp::Observation> receipts;
        check(lp::decodeDeferred(lp::encodeDeferred(simulation.snapshot()), checkpoint) &&
            lp::decodeObservations(lp::encodeObservations(inbox.snapshot()), receipts, lp::observationSchemaVersion) &&
            receipts.size() == (test.earlierHit ? 2 : 1) && receipts.front().foodSample == test.frozen &&
            simulation.restore(checkpoint) && inbox.restore(receipts), "Restore the exact prepared meal and any historical hit");
        simulation.setCalculationPaused(false);
        check(simulation.waitIdle(5s), "Settle only the numerical prefix");
        const auto fresh = boundary(test.refreshDay, disabled);
        const auto admitMeal = [&](const lp::Observation& receipt) {
            auto command = boundary(receipt.day, fresh.sample);
            check(inbox.prepareFood(command) && command.kind == lp::CommandKind::food && command.sample == test.frozen &&
                command.day == mealDay, "First meal gate and day survive retry and reload");
            check(inbox.canRefreshFoodSurvival(command, fresh) == !test.earlierHit,
                "A fresh provider read can follow food only if it cannot overtake a same-player receipt");
            if (test.earlierHit) return simulation.enqueue(meal.actor, command, 0ms);
            const std::array batch{lp::ActorCommand{meal.actor, command}, lp::ActorCommand{meal.actor, fresh}};
            return simulation.enqueueBatch(batch, 0ms);
        };

        simulation.setCalculationPaused(true);
        if (!test.earlierHit) {
            check(simulation.enqueue(meal.actor, prefix, 0ms) && !inbox.consumeFront(admitMeal) &&
                simulation.state(meal.actor)->pending == 1 && inbox.snapshot() == receipts,
                "With only one free slot, neither the meal nor its fresh sample may commit");
            simulation.setCalculationPaused(false);
            check(simulation.waitIdle(5s), "Release the last slot for the full meal batch");
            simulation.setCalculationPaused(true);
        }
        check(inbox.consumeFront(admitMeal), "Admit the meal or the complete meal and refresh");
        const auto queued = simulation.snapshot().actors.front().pending;
        check(queued.size() == (test.earlierHit ? 1 : 2) && queued.front().kind == lp::CommandKind::food &&
            queued.front().sample == test.frozen && queued.front().day == mealDay &&
            (test.earlierHit || (queued.back().kind == lp::CommandKind::advance && queued.back().sample == disabled &&
                                queued.back().day == test.refreshDay)),
            "The original meal and the current advance remain distinct ordered commands");
        simulation.setCalculationPaused(false);
        check(simulation.waitIdle(5s), "Settle the historical food at its own date");

        auto expected = lp::feedNutrition(initial.nutrition, mealDay, rules.foodPortion, rules, test.frozen);
        constexpr auto arms = static_cast<std::size_t>(lp::Region::arms);
        constexpr auto legs = static_cast<std::size_t>(lp::Region::legs);
        if (test.earlierHit) {
            check(inbox.pendingFor(meal.actor) == 1 && simulation.state(meal.actor)->tailDay == mealDay,
                "A later fresh read must leave the older hit admissible at its original date");
            check(inbox.consumeFront([&](const auto& receipt) {
                check(receipt == earlierHit, "Process the original raw hit before refreshing the provider sample");
                auto historical = boundary(receipt.day, disabled);
                historical.kind = lp::CommandKind::activity;
                historical.units = 1;
                historical.activity.weights[arms] = 1;
                historical.activity.energyPerUnit = 0.4;
                expected = lp::advanceNutrition(expected, receipt.day, rules, test.frozen);
                expected = lp::expendNutrition(expected, receipt.day, historical.activity.energyPerUnit, rules, disabled);
                return simulation.enqueue(meal.actor, historical, 0ms);
            }) && inbox.empty() && simulation.enqueue(meal.actor, fresh, 0ms) && simulation.waitIdle(5s),
                "Advance to the fresh sample only after the intervening hit");
        }
        check(inbox.empty(), "No raw food or activity remains after provider refresh");
        expected = lp::advanceNutrition(expected, fresh.day, rules, test.earlierHit ? disabled : test.frozen);
        check(lp::decodeDeferred(lp::encodeDeferred(simulation.snapshot()), checkpoint) &&
            checkpoint.actors.size() == 1 && checkpoint.actors.front().observation == disabled &&
            checkpoint.actors.front().state.day == fresh.day &&
            std::abs(checkpoint.actors.front().state.nutrition.reserve - expected.reserve) <= 1e-12 &&
            checkpoint.actors.front().committedSequence == 5 && simulation.restore(checkpoint),
            "Persist the fresh held sample, the original meal result and any historical activity exactly once");
        auto exercise = boundary(fresh.day + 1, disabled);
        exercise.kind = lp::CommandKind::activity;
        exercise.units = 2;
        exercise.activity.weights[legs] = 1;
        exercise.activity.energyPerUnit = 0.25;
        check(simulation.enqueue(meal.actor, exercise, 0ms) && simulation.waitIdle(5s), "First exercise after refreshing the held sample");
        const auto final = simulation.snapshot().actors.front();
        check(final.committedSequence == 6 && final.state.nutrition.day == exercise.day &&
            final.state.regions[legs].dailyLoad > 0 && (final.state.regions[arms].condition > 0) == test.earlierHit &&
            std::abs(final.state.nutrition.reserve - expected.reserve) <= 1e-12,
            "Disabled provider keeps the reserve through the next interval and exercise while regional training still applies");
    }
}
} // namespace lp::test::observations
