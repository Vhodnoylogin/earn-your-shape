#include "morphs/Projection.hpp"
#include "Cases.hpp"
#include "scheduling/MovementAdmission.hpp"

namespace lp::test::deferred {
void boundsAndControlReserve() {
    lp::Deferred queue({.maxActors = 2, .maxEvents = 3, .maxEventsPerActor = 2, .batchEvents = 1, .calculationPaused = true});
    check(queue.addActor(20, lp::initialState(0)) && queue.addActor(21, lp::initialState(0)), "bounded registration failed");
    check(!queue.addActor(22, lp::initialState(0)), "actor bound ignored");
    check(queue.enqueue(20, command(1), 0ms) && queue.enqueue(20, command(2), 0ms), "within bound failed");
    const auto snapshot = lp::encodeDeferred(queue.snapshot()); check(!queue.enqueue(20, command(3), 0ms), "peractor bound ignored");
    check(lp::encodeDeferred(queue.snapshot()) == snapshot, "rejected command mutated state");
    check(queue.enqueue(21, command(1), 0ms), "third normal event rejected"); check(!queue.enqueue(21, command(2), 0ms), "global bound ignored");
    for (const auto id : {20u, 21u}) { check(queue.setActive(id, false, command(3), 0ms), "reserved pause failed"); check(queue.setActive(id, true, command(4), 0ms), "reserved resume failed"); }
    check(!queue.setActive(20, false, command(5), 0ms), "peractor controls unbounded");
    auto invalid = command(4); invalid.day = std::numeric_limits<double>::quiet_NaN(); check(!queue.enqueue(21, invalid, 0ms), "NaN admitted");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "pressure drain timed out"); check(queue.stats().pending == 0, "admitted commands lost");
    // Worst supported selection toggle: every tracked actor must retain an off/on
    // boundary even when ordinary admission has reached its byte-budget limit.
    constexpr lp::ActorId firstNPC = 0x1000, endNPC = firstNPC + lp::maxOrdinaryActors;
    lp::Deferred crowded({.calculationPaused = true});
    for (auto id = firstNPC; id < endNPC; ++id) check(crowded.addActor(id, lp::initialState(0)), "4096 NPC registrations failed");
    std::size_t accepted{};
    for (unsigned round = 1; round <= 4; ++round) for (auto id = firstNPC; id < endNPC; ++id)
        if (crowded.enqueue(id, command(round), 0ms)) ++accepted;
    check(accepted > 0 && crowded.stats().rejected > 0, "normal queue pressure not reached");
    for (auto id = firstNPC; id < endNPC; ++id) {
        check(crowded.setActive(id, false, command(5), 0ms), "4096 reserved pause failed");
        check(crowded.setActive(id, true, command(6), 0ms), "4096 reserved resume failed");
    }
    for (auto id = firstNPC; id < endNPC; ++id) check(crowded.deferPause(id, command(7), 0ms), "4096 emergency pause failed");
    const auto bytes = lp::encodeDeferred(crowded.snapshot()); check(bytes.size() < 32 * 1024 * 1024, "save byte cap exceeded");
    lp::DeferredCheckpoint restored; check(lp::decodeDeferred(bytes, restored), "full pressure checkpoint decode failed");
    for (const auto& actor : restored.actors) check(actor.pendingPause && actor.pendingPause->day == 7 && !actor.admissionActive, "emergency cutoff missing from full pressure save");
    crowded.setCalculationPaused(false); check(crowded.waitIdle(20s), "crowded queue drain timed out");
    check(crowded.stats().commands == accepted + 12288, "admitted crowded events lost");
    crowded.clear();

    // Start with an old, byte-saturated NPC-only save. A later player enable
    // registers immediately, even though its ordinary actions must wait.
    lp::Deferred expanded({.calculationPaused = true, .reservePlayer = true});
    check(expanded.restore(restored) && expanded.stats().pending == 27648, "Full old NPC-only journal did not restore");
    check(!expanded.addActor(endNPC, lp::initialState(7)), "An extra NPC consumed the player slot");
    check(expanded.addActor(lp::playerActorId, lp::initialState(7), true, 7), "The player slot was blocked by the old NPC budget");
    check(!expanded.addActor(lp::playerActorId, lp::initialState(7)) && !expanded.enqueue(lp::playerActorId, command(8), 0ms),
        "Player identity duplicated or its events bypassed shared pressure");
    const auto expandedBytes = lp::encodeDeferred(expanded.snapshot());
    lp::DeferredCheckpoint roundTrip;
    check(lp::decodeDeferred(expandedBytes, roundTrip) && roundTrip.actors.size() == lp::maxOrdinaryActors + 1 &&
        roundTrip.actors.front().id == lp::playerActorId && expanded.restore(roundTrip), "Reserved player plus NPCs did not reload");
    roundTrip.actors.front().id = endNPC;
    check(!expanded.restore(roundTrip), "Extra nonplayer row accepted from a checkpoint");
    roundTrip.actors.front().id = lp::playerActorId;
    check(expanded.stats().actors == lp::maxOrdinaryActors + 1 && expanded.stats().pending == 27648 && expanded.state(lp::playerActorId)->active,
        "Expanded restore lost a record, a pending NPC action, or the independent player selection");

    expanded.setCalculationPaused(false); check(expanded.waitIdle(20s), "Expanded checkpoint drain timed out");
    check(expanded.stats().commands == 27648 && !expanded.state(firstNPC)->active && expanded.state(lp::playerActorId)->active,
        "Old NPC cutoffs affected the separate player record");
    const auto action = command(8);
    const auto body = profile();
    check(expanded.enqueue(lp::playerActorId, action, 0ms) &&
        expanded.requestProjection(lp::playerActorId, body, true, 44, 0ms) && expanded.waitIdle(5s), "New player action or projection failed");
    auto expected = lp::initialState(7); std::optional<lp::SurvivalSample> previous;
    reference(expected, previous, action);
    const auto result = expanded.takeResults(1);
    check(result.size() == 1 && result[0].id == lp::playerActorId && result[0].morphs == lp::evaluate(expected, *body, true),
        "The later-enabled player did not get the exact projection");
    std::vector<lp::SelectionChange> allOff;
    for (const auto& actor : roundTrip.actors) allOff.push_back({actor.id, false, command(9)});
    check(expanded.setActiveBatch(allOff, 0ms) && expanded.waitIdle(5s) && !expanded.state(lp::playerActorId)->active,
        "Full-size independent scope reload did not include the player");
}

void movementUnderBackpressure(const lp::Configuration& config) {
    constexpr lp::ActorId player = lp::playerActorId, firstNPC = 0x1000;
    constexpr auto endNPC = firstNPC + lp::maxOrdinaryActors;
    constexpr lp::DeferredOptions options{.calculationPaused = true, .reservePlayer = true, .reserveMovement = true};
    lp::Deferred queue(options);
    check(queue.addActor(player, lp::initialState(12), true, 7), "register movement player");
    for (auto id = firstNPC; id < endNPC; ++id)
        check(queue.addActor(id, lp::initialState(12), true, id), "register movement NPC");

    auto idle = command(12, lp::CommandKind::advance);
    idle.rules = config.settings.rules;
    idle.nutrition = config.settings.nutrition;
    std::size_t ordinary{};
    for (; ordinary < options.maxEvents; ++ordinary) {
        const auto id = firstNPC + static_cast<lp::ActorId>(ordinary % lp::maxOrdinaryActors);
        if (!queue.enqueue(id, idle, 0ms)) break;
    }
    check(ordinary == 11260 && queue.stats().pending == ordinary, "expected 4097-actor ordinary byte pressure");

    struct Subject {
        lp::ActorId id;
        double seconds;
        bool airborne;
        lp::MovementCapture movement;
        lp::State expected{lp::initialState(12)};
        std::optional<lp::SurvivalSample> held;
        double captured{};
    };
    std::array<Subject, 4> subjects{{{player, 1, false}, {firstNPC, 1, false},
        {firstNPC + 8, 15, false}, {firstNPC + 9, 15, true}}};
    const auto frame = [](float x, bool airborne = false) {
        return lp::MovementFrame{{x, 0, 0}, 1, 1, false, false, false, false, true, true, airborne};
    };
    for (auto& subject : subjects) {
        subject.movement.observe(frame(0), 0);
        auto sample = idle;
        sample.day = 12.01;
        const auto admitted = lp::captureMovement(queue, subject.movement, subject.id,
            frame(140, subject.airborne), subject.seconds, subject.seconds, config.settings, sample, 0ms);
        check(admitted == (subject.airborne ? lp::MovementAdmission::advanceRefused : lp::MovementAdmission::retained),
            "movement reserve missed a valid interval or admitted an excluded frame");
        if (admitted == lp::MovementAdmission::retained) {
            check(sample.kind == lp::CommandKind::activity && sample.units == subject.seconds, "first interval units lost");
            subject.captured += sample.units;
            reference(subject.expected, subject.held, sample);
        }
    }
    check(queue.stats().pending == ordinary + 3, "unexpected work entered the movement reserve");

    const auto encoded = lp::encodeDeferred(queue.snapshot());
    lp::DeferredCheckpoint saved;
    lp::Deferred restored(options);
    check(lp::decodeDeferred(encoded, saved) && lp::encodeDeferred(saved) == encoded && restored.restore(saved),
        "reserved movement did not survive checkpoint roundtrip");
    for (auto* simulation : {&queue, &restored}) simulation->setCalculationPaused(false);
    check(queue.waitIdle(10s) && restored.waitIdle(10s), "pressured prefix did not drain");
    check(queue.stats().commands == ordinary + 3 && restored.stats().commands == ordinary + 3,
        "co-save replay duplicated or lost a command");
    for (auto& subject : subjects) {
        same(queue.state(subject.id)->state, subject.expected);
        same(restored.state(subject.id)->state, subject.expected);
        auto sample = idle;
        sample.day = 12.02;
        check(lp::captureMovement(queue, subject.movement, subject.id, frame(280),
            subject.seconds, subject.seconds, config.settings, sample, 0ms) == lp::MovementAdmission::retained,
            "recovery capture was refused after draining pressure");
        check(sample.kind == (subject.airborne ? lp::CommandKind::advance : lp::CommandKind::activity),
            "recovery capture bridged the airborne endpoint");
        if (!subject.airborne) subject.captured += sample.units;
        reference(subject.expected, subject.held, sample);
    }
    check(queue.waitIdle(10s), "movement recovery did not drain");
    for (const auto& subject : subjects) same(queue.state(subject.id)->state, subject.expected);
    check(subjects[0].captured == 2 && subjects[1].captured == 2 && subjects[2].captured == 30 && subjects[3].captured == 0,
        "movement pressure did not preserve exactly 2/2/30/0 seconds");

    lp::Deferred perActor({.maxActors = 1, .maxEvents = 3, .maxEventsPerActor = 3,
        .calculationPaused = true, .reserveMovement = true});
    check(perActor.addActor(20, lp::initialState(0)) && perActor.enqueue(20, command(1), 0ms) &&
        perActor.enqueue(20, command(2), 0ms) && !perActor.enqueue(20, command(3), 0ms) &&
        perActor.enqueueMovement(20, command(3), 0ms) && !perActor.enqueueMovement(20, command(4), 0ms),
        "movement reserve escaped normal per-actor bounds");
    check(perActor.setActive(20, false, command(4), 0ms) && perActor.setActive(20, true, command(5), 0ms) &&
        perActor.deferPause(20, command(6), 0ms), "movement reserve consumed selection control capacity");
    check(lp::decodeDeferred(lp::encodeDeferred(perActor.snapshot()), saved) && saved.actors.front().pendingPause,
        "movement plus controls exceeded the existing checkpoint format");
}
void earliestDeadlineAndIdle() {
    lp::Deferred queue; queue.addActor(20, lp::initialState(0));
    check(queue.enqueue(20, command(1), 100ms), "timed admission failed");
    const auto begin = Clock::now();
    for (unsigned i = 0; i < 16; ++i) { std::this_thread::sleep_for(10ms); check(queue.enqueue(20, command(1 + (i + 1) * .01), 100ms), "timed append failed"); }
    check(queue.stats().jobs > 0 && Clock::now() - begin < 2s, "new observations indefinitely postponed due work");
    check(queue.waitIdle(5s), "timed queue timeout"); const auto jobs = queue.stats().jobs;
    std::this_thread::sleep_for(150ms); check(queue.stats().jobs == jobs, "idle worker polls/calculates actors without due work");
    // Cancellation can erase the due-map entry while the worker is inside a
    // timed wait. Exercise that resource boundary repeatedly from the producer.
    for (unsigned i = 0; i < 500; ++i) {
        check(queue.addActor(21, lp::initialState(0)), "timed lifetime register failed");
        check(queue.enqueue(21, command(1), std::chrono::hours(24)), "far due enqueue failed");
        if (i % 4 == 0) std::this_thread::yield();
        check(queue.removeActor(21), "timed lifetime retire failed");
    }
    check(queue.waitIdle(5s), "timed cancellation left orphan due work");
}
void codecAndExtremeValidation() {
    lp::Deferred queue({.maxActors = 1, .calculationPaused = true}); queue.addActor(20, lp::initialState(0));
    auto c = command(1); c.units = 0;
    c.rules.gain.fill(std::numeric_limits<double>::max()); c.rules.decay.fill(std::numeric_limits<double>::max());
    c.rules.graceDays = std::numeric_limits<double>::max(); c.rules.dailyLimit = std::numeric_limits<double>::max();
    c.activity.weights.fill(std::numeric_limits<double>::max()); c.activity.scale = std::numeric_limits<double>::max();
    c.activity.energyPerUnit = std::numeric_limits<double>::max();
    const auto empty = lp::encodeDeferred(queue.snapshot()); check(queue.enqueue(20, c, 0ms), "finite extreme command rejected");
    const auto full = lp::encodeDeferred(queue.snapshot());
    check(full.size() - empty.size() <= 1024, "worst numeric command exceeds charged byte bound");
    lp::DeferredCheckpoint decoded; check(lp::decodeDeferred(full, decoded), "finite extreme command roundtrip failed");
    for (std::size_t i = 0; i < full.size(); i += std::max<std::size_t>(1, full.size() / 100)) {
        auto corrupt = full; corrupt[i] ^= 0x40; check(!lp::decodeDeferred(corrupt, decoded), "mutated envelope accepted");
    }
    auto invalid = queue.snapshot(); invalid.actors[0].committedSequence = std::numeric_limits<std::uint64_t>::max();
    check(!queue.restore(invalid), "sequence overflow accepted");
    invalid = queue.snapshot(); invalid.actors[0].pending[0].day = -1; check(!queue.restore(invalid), "negative event time accepted");
    invalid = queue.snapshot(); invalid.actors[0].admissionActive = false; check(!queue.restore(invalid), "selection mismatch accepted");
    auto oversized = std::vector<std::uint8_t>(32 * 1024 * 1024 + 1); check(!lp::decodeDeferred(oversized, decoded), "oversized envelope accepted");
    queue.setCalculationPaused(false); check(queue.waitIdle(5s), "extreme worker timeout"); check(lp::valid(queue.state(20)->state), "finite extreme state corrupted");
}
} // namespace lp::test::deferred
