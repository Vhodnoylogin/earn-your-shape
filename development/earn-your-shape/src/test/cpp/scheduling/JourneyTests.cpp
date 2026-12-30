#include "scheduling/Deferred.hpp"
#include "scheduling/Observation.hpp"
#include "serialization/State.hpp"
#include "simulation/Simulation.hpp"
#include "support/Checks.hpp"

void journeyQueueTests() {
    using namespace lp;
    using lp::test::check;
    using namespace std::chrono_literals;
    Observation meal;
    meal.kind = ObservationKind::food;
    meal.actor = playerActorId;
    meal.actorOrigin = {OriginState::eligible, 7, 0x13746};
    meal.source = 0x64b3d;
    meal.day = 1.5;
    meal.foodRules = NutritionRules{NutritionMode::standalone};
    Observation trip;
    trip.kind = ObservationKind::fastTravel;
    trip.actor = meal.actor;
    trip.actorOrigin = meal.actorOrigin;
    trip.units = 1.25;
    trip.day = 3;
    trip.travel = TravelPolicy{25, true};
    ObservationInbox inbox;
    check(inbox.push(meal) && inbox.push(trip) && inbox.pendingFor(playerActorId) == 2,
        "Meal and arrival did not share chronological admission");
    const auto raw = encodeObservations(inbox.snapshot());
    std::vector<Observation> receipts;
    check(raw[4] == 5 && !decodeObservations(raw, receipts, 4) && decodeObservations(raw, receipts, 5) &&
        receipts == std::vector{meal, trip}, "Pending travel was not restored after the earlier meal");
    auto invalid = trip;
    invalid.travel = TravelPolicy{32, false};
    check(!valid(invalid), "Invalid pending percentage");
    invalid = trip; invalid.actor = 0x15;
    check(!valid(invalid), "NPC received a player journey");
    invalid = trip; invalid.travel.reset();
    check(!valid(invalid), "Journey without a travel policy");
    invalid = meal; invalid.travel = trip.travel;
    check(!valid(invalid), "Meal with a travel policy");
    check(encodeObservations(std::array{meal})[4] == 4, "Ordinary inbox schema changed");

    const auto start = initialState(1);
    DeferredCommand first;
    first.kind = CommandKind::food;
    first.day = meal.day;
    first.nutrition = *meal.foodRules;
    first.units = 1;
    DeferredCommand last;
    last.kind = CommandKind::fastTravel;
    last.nutrition = first.nutrition;
    last.day = trip.day;
    last.units = trip.units;
    last.travel = *trip.travel;
    last.activity = {{0, 0, 0, 0.1, 0, 0.5}, 0.001, 0.0001};
    Deferred frozen({.calculationPaused = true});
    check(frozen.addActor(playerActorId, start) && frozen.addActor(0x15, start), "Travel fixtures");
    check(!frozen.enqueue(0x15, last), "Player journey on an NPC");
    auto bad = last; bad.travel.inactivityPercent = 63;
    check(!frozen.enqueue(playerActorId, bad), "Invalid rate admitted");
    bad = last; bad.units = 2;
    check(!frozen.enqueueBatch(std::array{ActorCommand{playerActorId, first}, ActorCommand{playerActorId, bad}}) &&
        frozen.stats().pending == 0, "Travel overlapped a pending meal");
    check(frozen.enqueueBatch(std::array{ActorCommand{playerActorId, first}, ActorCommand{playerActorId, last}}),
        "Valid meal and journey not admitted");
    check(!frozen.enqueue(playerActorId, last), "Travel admitted twice");
    const auto watermarked = encodeDeferred(frozen.snapshot());
    DeferredCheckpoint checkpoint;
    check(watermarked[4] == 4 && decodeDeferred(watermarked, checkpoint) && encodeDeferred(checkpoint) == watermarked,
        "Pending numerical journey lost in co-save");
    Deferred restored;
    check(restored.restore(checkpoint) && restored.waitIdle(5s), "Travel replay failed");
    const auto fed = simulate(start, meal.day, {}, first.nutrition, {}, {}, Meal{1});
    const auto expected = simulate(fed, trip.day, {}, last.nutrition, {}, {}, FastTravel{trip.units, *trip.travel, last.activity});
    check(encode(restored.state(playerActorId)->state) == encode(expected) &&
        encode(restored.state(0x15)->state) == encode(start), "Worker replay diverged");
    check(encodeDeferred(restored.snapshot())[4] == 2, "Ordinary checkpoint schema changed");
}
