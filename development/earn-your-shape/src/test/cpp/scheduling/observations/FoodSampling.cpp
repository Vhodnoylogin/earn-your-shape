#include "Cases.hpp"

namespace lp::test::observations {
void frozenFoodSampling() {
    const lp::SurvivalSample hungry{true, true, 0.4, 0.08};
    const lp::SurvivalSample fed{true, true, 0, 0.08};
    const lp::SurvivalSample unavailable{false, true, 0, 0.08};
    const lp::SurvivalSample disabled{true, false, 0, 0.08};
    const lp::SurvivalSample unknownMode{false, false, 0, 0.08, false};
    const lp::ObservationOrigin human{lp::OriginState::eligible, 7, 0x13746};
    const lp::NutritionState initial{0.25, 123.125};
    lp::NutritionRules rules; rules.mode = lp::NutritionMode::survival;
    const auto onePortion = rules.foodPortion / rules.basalPerDay / rules.reserveDays;
    // This fake provider changes before numerical capacity returns. Physiology
    // runs only on successful admission, using the receipt's first safe sample.
    for (const auto first : {hungry, fed, unavailable, disabled, unknownMode}) {
        lp::ObservationInbox live;
        auto meal = food(); meal.actorOrigin = human;
        check(live.push(meal), "Sampled food fixture admission");
        auto provider = first;
        unsigned providerReads{}, creditedMeals{};
        auto prepare = [&](lp::ObservationInbox& inbox, bool capacity, lp::NutritionState& state) {
            return inbox.consumeFront([&](const lp::Observation& receipt) {
                if (!receipt.foodSample) { ++providerReads; check(inbox.freezeFoodSample(provider), "First food sample freeze"); }
                check(receipt.foodSample == first, "Preparation uses the first provider sample");
                if (!capacity) return false;
                state = lp::feedNutrition(state, receipt.day, rules.foodPortion, rules, *receipt.foodSample);
                ++creditedMeals;
                return true;
            });
        };
        auto liveState = initial;
        check(!prepare(live, false, liveState) && liveState.reserve == initial.reserve && !creditedMeals,
            "Refused preparation cannot feed physiology");
        auto frozen = live.snapshot();
        check(frozen.size() == 1 && frozen[0].foodSample == first, "Refusal retains first sample");
        auto untouched = frozen[0]; untouched.foodSample.reset();
        check(untouched == meal && live.pendingFor(meal.actor) == 1 && live.size() == 1,
            "Freezing changes no day, origin, FIFO length or participant count");
        provider = first == fed ? hungry : fed;
        check(live.freezeFoodSample(provider) && live.snapshot() == frozen,
            "Explicit repeated freeze never overwrites any valid first sample");
        check(!prepare(live, false, liveState) && live.snapshot() == frozen && providerReads == 1,
            "Changed provider and repeated refusal retain the original decision");
        std::vector<lp::Observation> loaded;
        check(lp::decodeObservations(lp::encodeObservations(frozen), loaded) && loaded == frozen,
            "Frozen sample survives LPIN roundtrip");
        lp::ObservationInbox restored;
        check(restored.restore(loaded) && restored.pendingFor(meal.actor) == 1, "Frozen food restore preserves participant count");
        auto loadedState = initial;
        check(prepare(live, true, liveState) && prepare(restored, true, loadedState), "Both continuation paths admit exactly one meal");
        const auto expected = first == fed ? initial.reserve + onePortion : initial.reserve;
        check(std::abs(liveState.reserve - expected) <= 1e-12 && liveState.reserve == loadedState.reserve,
            "Admission timing and save/load cannot change the sampled meal gate");
        check(!prepare(live, true, liveState) && !prepare(restored, true, loadedState) && creditedMeals == 2 &&
            providerReads == 1 && !live.pendingFor(meal.actor) && !restored.pendingFor(meal.actor),
            "Acknowledged meal is never fed twice and retry never rereads provider");
        lp::ObservationInbox invalidated;
        check(invalidated.restore(frozen) && invalidated.invalidateOrigins(meal.actor) == 1 &&
            invalidated.snapshot()[0].foodSample == first && !lp::sameEligibleOrigin(invalidated.snapshot()[0].actorOrigin, human),
            "Origin invalidation preserves sample without restoring food eligibility");
    }
    {
        lp::ObservationInbox inbox;
        check(!inbox.freezeFoodSample(fed) && inbox.empty(), "Empty FIFO cannot freeze food sample");
        check(inbox.push(hit()) && inbox.push(food()), "Nonfood-head fixture");
        const auto before = inbox.snapshot();
        check(!inbox.freezeFoodSample(fed) && inbox.snapshot() == before && inbox.pendingFor(0x14) == 1 &&
            inbox.pendingFor(0xFF000123) == 1 && inbox.pendingFor(food().actor) == 1,
            "Freeze cannot skip a nonfood head or mutate participants");
        (void)inbox.pop(1);
        const auto unsampled = inbox.snapshot();
        for (const auto invalid : {lp::SurvivalSample{true, true, -0.1, 0.08},
                lp::SurvivalSample{true, true, 1.1, 0.08}, lp::SurvivalSample{true, true, 0, 1},
                lp::SurvivalSample{true, true, std::numeric_limits<double>::quiet_NaN(), 0.08},
                lp::SurvivalSample{true, true, 0, 0.08, false}}) {
            check(!inbox.freezeFoodSample(invalid) && inbox.snapshot() == unsampled,
                "Invalid input cannot freeze or mutate an unsampled food head");
            auto bad = food(); bad.foodSample = invalid;
            check(!lp::valid(bad) && !inbox.push(bad), "Invalid food sample cannot enter inbox");
        }
        check(inbox.freezeFoodSample(fed), "Freeze valid sample after rejected inputs");
        const auto sampled = inbox.snapshot();
        check(!inbox.freezeFoodSample({true, true, 0, std::numeric_limits<double>::infinity()}) && inbox.snapshot() == sampled,
            "Invalid retry input cannot alter an already frozen food sample");
        auto bad = hit(); bad.foodSample = fed;
        check(!lp::valid(bad) && !inbox.push(bad), "Hit cannot carry food sample");
        bad = activity(); bad.foodSample = fed;
        check(!lp::valid(bad) && !inbox.push(bad), "API activity cannot carry food sample");
        auto off = rules; off.mode = lp::NutritionMode::off;
        check(lp::feedNutrition(initial, initial.day, off.foodPortion, off, *sampled[0].foodSample).reserve == initial.reserve,
            "Frozen sample cannot enable food credit under off rules");
    }
    {
        lp::ObservationInbox inbox;
        auto meal = food(); meal.actorOrigin = human;
        check(inbox.push(meal), "Freeze-then-throw fixture admission");
        bool threw{};
        try {
            inbox.consumeFront([&](const lp::Observation&) -> bool {
                check(inbox.freezeFoodSample(fed), "First sample freezes before failed preparation");
                throw std::runtime_error("preparation failed after sample freeze");
            });
        } catch (const std::runtime_error&) { threw = true; }
        auto expected = meal; expected.foodSample = fed;
        check(threw && inbox.snapshot() == std::vector{expected} && inbox.pendingFor(meal.actor) == 1,
            "Preparation exception retains frozen sample, original origin/day and participant count");
        check(inbox.freezeFoodSample(hungry) && inbox.snapshot() == std::vector{expected},
            "Retry after exception cannot replace the first provider sample");
    }
    auto meal = food(); meal.actorOrigin = human; meal.foodSample = fed;
    const auto bytes = lp::encodeObservations(std::span{&meal, 1});
    const auto json = nlohmann::json::parse(std::string(bytes.begin() + 12, bytes.end() - 4));
    for (const auto& invalid : {nlohmann::json::object(), nlohmann::json::array(),
            nlohmann::json::array({true, true, 0, 0.08}), nlohmann::json::array({true, true, 0, 0.08, true, 0}),
            nlohmann::json::array({1, true, 0, 0.08, true}), nlohmann::json::array({true, 1, 0, 0.08, true}),
            nlohmann::json::array({true, true, 0, 0.08, 1}), nlohmann::json::array({true, true, true, 0.08, true}),
            nlohmann::json::array({true, true, 0, "0.08", true}), nlohmann::json::array({true, true, -1, 0.08, true}),
            nlohmann::json::array({true, true, 2, 0.08, true}), nlohmann::json::array({true, true, 0, 1, true}),
            nlohmann::json::array({true, true, 0, 0.08, false})}) {
        auto bad = json; bad[0][12] = invalid; rejected(framed(bad.dump(), lp::observationSchemaVersion));
    }
    auto nonfood = json; nonfood[0][0] = 0; nonfood[0][3] = 0;
    rejected(framed(nonfood.dump(), lp::observationSchemaVersion));
    nonfood = json; nonfood[0][0] = 2; nonfood[0][3] = 0; nonfood[0][7] = "smithing";
    rejected(framed(nonfood.dump(), lp::observationSchemaVersion));
    auto v3 = json; v3[0].erase(v3[0].begin() + 13);
    std::vector<lp::Observation> migrated;
    check(lp::decodeObservations(framed(v3.dump(), 3), migrated) && migrated == std::vector{meal},
        "LPIN v3 preserves its frozen sample while leaving food rules unassigned");
    auto v2 = v3; v2[0].erase(v2[0].begin() + 12);
    auto unsampledMeal = meal; unsampledMeal.foodSample.reset();
    check(lp::decodeObservations(framed(v2.dump(), 2), migrated) && migrated == std::vector{unsampledMeal},
        "LPIN v2 migration preserves origins and awaits first food sample");
    lp::ObservationInbox legacy;
    check(legacy.restore(migrated) && legacy.freezeFoodSample(hungry) && legacy.snapshot()[0].foodSample == hungry,
        "Migrated v2 food freezes on later safe preparation");
    auto v1 = v2; v1[0].erase(v1[0].begin() + 10, v1[0].end());
    check(lp::decodeObservations(framed(v1.dump(), 1), migrated) && !migrated[0].foodSample &&
        migrated[0].actorOrigin.state == lp::OriginState::unknown && !lp::sameEligibleOrigin(migrated[0].actorOrigin, human),
        "LPIN v1 remains unsampled and excluded for unknown provenance");
    auto nullSample = v3; nullSample[0][12] = nullptr;
    check(lp::decodeObservations(framed(nullSample.dump(), 3), migrated) && migrated == std::vector{unsampledMeal},
        "LPIN v3 allows a not-yet-sampled food receipt");
}
} // namespace lp::test::observations
