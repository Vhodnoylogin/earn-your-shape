#include "morphs/Projection.hpp"
#include "Cases.hpp"
#include <nlohmann/json.hpp>
#include "support/Resources.hpp"
#include <fstream>
#include <iostream>
#include <string_view>
#include <filesystem>

namespace lp::test::deferred {
void exactSequentialAndProfiles(const lp::Configuration& config) {
    for (const auto& id : {"himbo", "cbbe", "3ba", "bhunp"}) {
        lp::Deferred queue; check(queue.addActor(20, lp::initialState(0), true, 7), "register failed");
        auto expected = lp::initialState(0); std::optional<lp::SurvivalSample> held;
        for (unsigned i = 0; i < 300; ++i) {
            auto c = command(i * .17, i % 7 == 0 ? lp::CommandKind::food : lp::CommandKind::activity);
            c.rules.gain.fill(i < 90 ? .12 : .21); c.rules.decay.fill(i < 160 ? .035 : .067);
            c.nutrition.mode = i < 150 ? lp::NutritionMode::standalone : lp::NutritionMode::automatic;
            c.sample = {i >= 180, i >= 180, (i % 6) * .18, .08, true};
            check(queue.enqueue(20, c, 0ms), "admission failed"); reference(expected, held, c);
        }
        const auto body = std::make_shared<const lp::Profile>(config.profiles.at(id));
        check(queue.requestProjection(20, body, true, 44, 0ms), "projection failed");
        check(queue.waitIdle(10s), "exact worker timeout"); same(queue.state(20)->state, expected);
        const auto results = queue.takeResults(8); check(results.size() == 1, "result coalescing failed");
        check(results[0].morphs == lp::evaluate(expected, *body, true), "actual body projection mismatch");
        check(results[0].token == 44 && results[0].id == 20, "result identity mismatch");
        check(queue.state(20)->baseId == 7, "base identity not retained");
    }
}
void inflightSaveAndLoad() {
    lp::Deferred queue({.calculationPaused = true}); check(queue.addActor(20, lp::initialState(0)), "register failed");
    const auto first = command(.5), second = command(1.5, lp::CommandKind::food);
    check(queue.enqueue(20, first, 0ms), "enqueue failed"); eventually([&] { return queue.stats().inFlight == 1; });
    check(queue.enqueue(20, second, 0ms), "append after prefix failed");
    const auto before = queue.snapshot(); check(before.actors[0].pending.size() == 2 && before.actors[0].committedSequence == 0, "in-flight prefix omitted from snapshot");
    const auto bytes = lp::encodeDeferred(before); lp::DeferredCheckpoint restored;
    check(lp::decodeDeferred(bytes, restored), "checkpoint roundtrip failed");
    check(lp::encodeDeferred(restored) == bytes, "checkpoint changed on roundtrip");
    check(queue.restore(restored), "restore failed");
    auto p = profile(); check(queue.requestProjection(20, p, true, 10, 0ms), "projection failed");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "restore worker timeout");
    auto expected = lp::initialState(0); std::optional<lp::SurvivalSample> held; reference(expected, held, first); reference(expected, held, second);
    same(queue.state(20)->state, expected); check(queue.snapshot().actors[0].committedSequence == 2, "prefix replayed twice");
    check(queue.stats().stale >= 1, "old session result not rejected");
    check(queue.takeResults(1).at(0).token == 10, "restored projection wrong token");
    auto bad = bytes; bad[bad.size() / 2] ^= 1; auto retained = restored;
    check(!lp::decodeDeferred(bad, restored), "checksum corruption accepted");
    check(lp::encodeDeferred(restored) == lp::encodeDeferred(retained), "decode failure mutated destination");
    check(!lp::decodeDeferred(std::span<const std::uint8_t>(bytes).first(bytes.size() - 1), restored), "truncation accepted");
    retained.actors.push_back(retained.actors[0]); check(!queue.restore(retained), "duplicate actor accepted"); same(queue.state(20)->state, expected);
}
void sessionTransitionsAndRetirement() {
    lp::Deferred queue({.calculationPaused = true}); check(queue.addActor(20, lp::initialState(0), true, 7), "register A failed");
    const auto a = command(2); check(queue.enqueue(20, a, 0ms), "A enqueue failed");
    eventually([&] { return queue.stats().inFlight == 1; }); const auto saveA = queue.snapshot();
    queue.clear(); check(queue.addActor(20, lp::initialState(40), true, 9), "register B failed"); const auto saveB = queue.snapshot();
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "B timeout"); same(queue.state(20)->state, lp::initialState(40));
    check(queue.restore(saveA) && queue.waitIdle(10s), "A restore failed");
    auto expectedA = lp::initialState(0); std::optional<lp::SurvivalSample> held; reference(expectedA, held, a); same(queue.state(20)->state, expectedA);
    check(queue.restore(saveB) && queue.waitIdle(10s), "B restore failed"); same(queue.state(20)->state, lp::initialState(40));
    queue.setCalculationPaused(true); const auto renewedCommand = command(41);
    check(queue.enqueue(20, renewedCommand, 0ms), "renew enqueue failed"); eventually([&] { return queue.stats().inFlight == 1; });
    const auto beforeRenew = lp::encodeDeferred(queue.snapshot()); const auto oldIncarnation = queue.state(20)->incarnation;
    const auto staleBeforeRenew = queue.stats().stale;
    check(queue.renewActor(20), "renew failed");
    check(queue.state(20)->incarnation != oldIncarnation && lp::encodeDeferred(queue.snapshot()) == beforeRenew, "renew lost checkpoint or admitted prefix");
    check(queue.requestProjection(20, profile(), true, 55, 0ms), "renew profile request failed");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "renew timeout");
    auto renewedExpected = lp::initialState(40); std::optional<lp::SurvivalSample> renewedHeld;
    reference(renewedExpected, renewedHeld, renewedCommand); same(queue.state(20)->state, renewedExpected);
    check(queue.snapshot().actors[0].committedSequence == 1 && queue.stats().stale > staleBeforeRenew, "renew prefix duplicated or old job committed");
    check(queue.takeResults(1).at(0).token == 55, "renew published stale projection");
    queue.setCalculationPaused(true); check(queue.enqueue(20, command(42), 0ms), "retire enqueue failed"); eventually([&] { return queue.stats().inFlight == 1; });
    const auto incarnation = queue.state(20)->incarnation; check(queue.removeActor(20), "retire failed");
    check(queue.addActor(20, lp::initialState(5), true, 10), "reuse registration failed");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "retire timeout"); same(queue.state(20)->state, lp::initialState(5));
    check(queue.state(20)->incarnation != incarnation && queue.state(20)->baseId == 10, "reused identity inherited incarnation");
}
void projectionInvalidationAndPause() {
    lp::Deferred queue({.calculationPaused = true}); queue.addActor(20, lp::initialState(0));
    const auto c = command(.5); queue.enqueue(20, c, 0ms); eventually([&] { return queue.stats().inFlight == 1; });
    auto p = profile(); queue.requestProjection(20, p, false, 100, 0ms); queue.requestProjection(20, p, true, 101, 0ms);
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "projection replacement timeout");
    auto result = queue.takeResults(1); check(result.size() == 1 && result[0].token == 101, "old profile/config published");
    auto expected = queue.state(20)->state; const auto beforeReserve = expected.nutrition.reserve;
    auto pause = command(.5, lp::CommandKind::advance); check(queue.setActive(20, false, pause, 0ms), "pause rejected");
    check(!queue.enqueue(20, command(10), 0ms), "inactive activity admitted");
    auto resume = command(100.5, lp::CommandKind::advance); check(queue.setActive(20, true, resume, 0ms), "resume rejected");
    check(queue.waitIdle(10s), "pause/resume timeout");
    expected.day += 100; expected.quotaDay = 100; expected.nutrition.day += 100;
    for (auto& region : expected.regions) region.lastActiveDay += 100;
    same(queue.state(20)->state, expected); check(queue.state(20)->state.nutrition.reserve == beforeReserve, "disabled interval charged nutrition");
    const auto saved = queue.snapshot(); check(saved.actors[0].active && saved.actors[0].admissionActive, "selection persistence wrong");
}
void durableSelectionAndAtomicBatch() {
    lp::Deferred queue({.maxActors = 2, .maxEvents = 3, .maxEventsPerActor = 2, .batchEvents = 1, .calculationPaused = true});
    check(queue.addActor(20, lp::initialState(0)) && queue.addActor(21, lp::initialState(0)), "selection register failed");
    check(queue.enqueue(20, command(1), 0ms) && queue.enqueue(20, command(2), 0ms), "selection event admit failed");
    check(queue.setActive(20, false, command(3), 0ms) && queue.setActive(20, true, command(4), 0ms), "normal control reserve failed");
    const auto before = lp::encodeDeferred(queue.snapshot());
    const std::array<lp::SelectionChange, 2> changes{{{21, false, command(5)}, {20, false, command(5)}}};
    check(!queue.setActiveBatch(changes, 0ms), "partially full batch accepted");
    check(lp::encodeDeferred(queue.snapshot()) == before && queue.state(21)->active, "failed batch partly changed selection");
    check(queue.deferPause(20, command(5), 0ms), "emergency cutoff not retained");
    check(!queue.setActive(20, true, command(6), 0ms), "opposite transition bypassed emergency cutoff");
    check(!queue.enqueue(20, command(6), 0ms), "activity admitted beyond durable cutoff");
    const auto checkpoint = queue.snapshot(); check(checkpoint.actors[0].pendingPause && checkpoint.actors[0].pendingPause->day == 5, "durable cutoff absent from checkpoint");
    check(!queue.state(20)->active && queue.state(20)->tailDay == 5, "tail timestamp/selection excludes durable cutoff");
    const auto beforeRenew = lp::encodeDeferred(checkpoint);
    check(queue.renewActor(20) && lp::encodeDeferred(queue.snapshot()) == beforeRenew, "renew lost durable emergency cutoff");
    lp::DeferredCheckpoint restored; check(lp::decodeDeferred(lp::encodeDeferred(checkpoint), restored), "durable cutoff codec failed");
    check(queue.restore(restored), "durable cutoff restore failed");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "durable cutoff drain timeout");
    const auto final = queue.snapshot(); check(!queue.state(20)->active && queue.state(20)->state.day == 5 && !final.actors[0].pendingPause, "durable cutoff not folded exactly");
    check(final.actors[0].committedSequence == 5, "durable cutoff duplicated/lost");
    const auto reserve = queue.state(20)->state.nutrition.reserve;
    check(queue.setActiveBatch(std::array<lp::SelectionChange, 2>{{{20, true, command(9)}, {21, false, command(9)}}}, 0ms), "drained atomic batch failed");
    check(queue.waitIdle(10s), "drained batch timeout");
    check(queue.state(20)->active && !queue.state(21)->active && queue.state(20)->state.nutrition.reserve == reserve, "atomic batch pause/resume state wrong");
}
void atomicOrdinaryAdmission() {
    lp::Deferred queue({.maxActors = 2, .maxEvents = 8, .maxEventsPerActor = 2, .batchEvents = 1, .calculationPaused = true});
    check(queue.addActor(20, lp::initialState(0)) && queue.addActor(21, lp::initialState(0)), "action batch register failed");
    const auto first = command(1), second = command(2), hit = command(3), block = command(3);
    check(queue.enqueue(21, first, 0ms) && queue.enqueue(21, second, 0ms), "fill target queue failed");
    eventually([&] { return queue.stats().inFlight == 1; });
    const std::array<lp::ActorCommand, 2> receipt{{{20, hit}, {21, block}}};
    const auto before = lp::encodeDeferred(queue.snapshot());
    const auto scheduled = queue.stats().scheduled;
    check(!queue.enqueueBatch(receipt, 0ms), "full second recipient accepted batch");
    check(lp::encodeDeferred(queue.snapshot()) == before && queue.state(20)->pending == 0,
        "refused batch partially trained first recipient");
    check(queue.stats().scheduled == scheduled, "refused batch changed scheduling");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "pre-retry drain failed");
    check(queue.enqueueBatch(receipt, 0ms) && queue.waitIdle(10s), "same receipt retry failed");
    auto expectedAttack = lp::initialState(0), expectedBlock = lp::initialState(0);
    std::optional<lp::SurvivalSample> attackerHeld, blockerHeld;
    reference(expectedAttack, attackerHeld, hit);
    reference(expectedBlock, blockerHeld, first); reference(expectedBlock, blockerHeld, second); reference(expectedBlock, blockerHeld, block);
    same(queue.state(20)->state, expectedAttack); same(queue.state(21)->state, expectedBlock);
    const auto finished = queue.snapshot();
    check(finished.actors[0].committedSequence == 1 && finished.actors[1].committedSequence == 3 && queue.stats().commands == 4,
        "retried receipt duplicated or lost an action");

    lp::Deferred repeated({.maxActors = 2, .maxEvents = 6, .maxEventsPerActor = 3, .calculationPaused = true});
    check(repeated.addActor(20, lp::initialState(0)) && repeated.addActor(21, lp::initialState(0)), "repeated batch register failed");
    const auto empty = lp::encodeDeferred(repeated.snapshot());
    const std::array<lp::ActorCommand, 3> unordered{{{20, command(2)}, {21, command(1)}, {20, command(1)}}};
    check(!repeated.enqueueBatch(unordered, 0ms) && lp::encodeDeferred(repeated.snapshot()) == empty,
        "same-actor batch ignored chronological order");
    const std::array<lp::ActorCommand, 3> ordered{{{20, command(1)}, {21, command(1)}, {20, command(2)}}};
    check(repeated.enqueueBatch(ordered, 0ms), "ordered repeated-actor batch rejected");
    const auto retained = lp::encodeDeferred(repeated.snapshot());
    const auto unchanged = [&] { check(lp::encodeDeferred(repeated.snapshot()) == retained, "failed action batch changed checkpoint"); };
    check(!repeated.enqueueBatch(std::array<lp::ActorCommand, 2>{{{20, command(3)}, {20, command(4)}}}, 0ms), "repeated actor exceeded per-actor limit"); unchanged();
    check(!repeated.enqueueBatch(std::array<lp::ActorCommand, 2>{{{21, command(2)}, {99, command(2)}}}, 0ms), "unknown recipient accepted"); unchanged();
    check(!repeated.enqueueBatch(std::array<lp::ActorCommand, 2>{{{21, command(2)}, {20, command(1)}}}, 0ms), "older second recipient accepted"); unchanged();
    auto invalid = command(3); invalid.units = std::numeric_limits<double>::infinity();
    check(!repeated.enqueueBatch(std::array<lp::ActorCommand, 2>{{{21, command(2)}, {20, invalid}}}, 0ms), "nonfinite batch action accepted"); unchanged();
    check(!repeated.enqueueBatch(std::array<lp::ActorCommand, 2>{{{21, command(2)}, {20, command(3, lp::CommandKind::pause)}}}, 0ms), "action batch admitted selection control"); unchanged();
    check(repeated.enqueueBatch({}, 0ms), "empty action batch must be a no-op"); unchanged();
    repeated.setCalculationPaused(false); check(repeated.waitIdle(10s), "repeated batch drain failed");
    auto repeatedExpected = lp::initialState(0); std::optional<lp::SurvivalSample> repeatedHeld;
    reference(repeatedExpected, repeatedHeld, ordered[0].command); reference(repeatedExpected, repeatedHeld, ordered[2].command);
    same(repeated.state(20)->state, repeatedExpected);

    lp::Deferred global({.maxActors = 2, .maxEvents = 3, .maxEventsPerActor = 3, .calculationPaused = true});
    check(global.addActor(20, lp::initialState(0)) && global.addActor(21, lp::initialState(0)), "global batch register failed");
    check(global.enqueueBatch(std::array<lp::ActorCommand, 2>{{{20, command(1)}, {21, command(1)}}}, 0ms), "initial global batch failed");
    const auto globalBefore = lp::encodeDeferred(global.snapshot());
    check(!global.enqueueBatch(std::array<lp::ActorCommand, 2>{{{20, command(2)}, {21, command(2)}}}, 0ms) &&
        lp::encodeDeferred(global.snapshot()) == globalBefore, "global batch capacity was not atomic");

    // Sequence capacity is checked against the whole same-actor prefix, not
    // separately against the unchanged original checkpoint for each entry.
    lp::Deferred sequences({.maxActors = 2, .calculationPaused = true});
    lp::DeferredCheckpoint sequenceCheckpoint;
    for (const auto id : {20u, 21u}) {
        lp::ActorCheckpoint actor; actor.id = id; actor.state = lp::initialState(0);
        actor.committedSequence = std::numeric_limits<std::uint64_t>::max() - 1;
        sequenceCheckpoint.actors.push_back(actor);
    }
    check(sequences.restore(sequenceCheckpoint), "sequence boundary restore failed");
    const auto sequenceBefore = lp::encodeDeferred(sequences.snapshot());
    check(!sequences.enqueueBatch(std::array<lp::ActorCommand, 3>{{{20, command(1)}, {21, command(1)}, {20, command(2)}}}, 0ms) &&
        lp::encodeDeferred(sequences.snapshot()) == sequenceBefore, "batch overflowed sequence or partially admitted");
    check(sequences.enqueueBatch(std::array<lp::ActorCommand, 2>{{{20, command(1)}, {21, command(1)}}}, 0ms), "last available sequence slots rejected");
    sequences.setCalculationPaused(false); check(sequences.waitIdle(10s), "last sequence slots failed to drain");
    for (const auto& actor : sequences.snapshot().actors)
        check(actor.committedSequence == std::numeric_limits<std::uint64_t>::max(), "last sequence slot lost");

    // At 4096 actors the byte reserve binds before maxEvents. Retain exactly one
    // normal charged slot, then reject a two-recipient receipt without mutation.
    lp::Deferred bytes({.calculationPaused = true});
    lp::DeferredCheckpoint crowded;
    for (std::uint32_t id = 1; id <= 4096; ++id) {
        lp::ActorCheckpoint actor; actor.id = id; actor.state = lp::initialState(0);
        actor.pending.assign(id <= 3071 ? 4 : 3, command(1));
        crowded.actors.push_back(std::move(actor));
    }
    check(bytes.restore(crowded), "byte-pressure restore failed");
    const auto byteBefore = lp::encodeDeferred(bytes.snapshot());
    check(bytes.stats().pending == 15359, "byte-pressure fixture count wrong");
    check(!bytes.enqueueBatch(std::array<lp::ActorCommand, 2>{{{1, command(2)}, {2, command(2)}}}, 0ms) &&
        lp::encodeDeferred(bytes.snapshot()) == byteBefore, "byte reserve did not reject complete receipt");
    check(bytes.enqueue(1, command(2), 0ms), "last normal byte slot rejected");
}
} // namespace lp::test::deferred

int main(int argc, char** argv) {
    using namespace lp::test::deferred;
    using lp::test::check;
    try {
        const auto resources = argc >= 4 ? std::filesystem::path(argv[3]) : lp::test::mainResources;
        const auto config = lp::loadConfiguration(resources);
        if (argc >= 3 && std::string_view(argv[1]) == "--benchmark") {
            const auto report = benchmark(config); std::ofstream output(argv[2]); check(static_cast<bool>(output), "benchmark report open failed");
            output << report.dump(2) << '\n'; check(static_cast<bool>(output), "benchmark report write failed"); std::cout << report.dump(2) << '\n'; return 0;
        }
        foregroundReadyService(config);
        invalidatedReadyDoesNotFillPublicationPass(config); admittedPauseSuppressesInFlightPublication();
        exactSequentialAndProfiles(config); inflightSaveAndLoad(); sessionTransitionsAndRetirement();
        projectionInvalidationAndPause(); durableSelectionAndAtomicBatch(); atomicOrdinaryAdmission(); boundsAndControlReserve(); earliestDeadlineAndIdle(); codecAndExtremeValidation();
        movementUnderBackpressure(config);
        std::cout << "Deferred: 13 groups passed; bounded foreground publication, ready invalidation, 4 actual profiles, exact replay, in-flight save, session/reuse rejection, durable selection/action batch, pressure, due/idle, 2/2/30/0 s movement and checkpoint under saturation\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "Deferred test failure: " << e.what() << '\n'; return 1; }
}
