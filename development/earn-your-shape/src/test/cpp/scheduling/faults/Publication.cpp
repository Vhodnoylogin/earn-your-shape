#include "morphs/Projection.hpp"
#include "Cases.hpp"

namespace lp::test::faults {
void readyPublicationFailure() {
    const auto body = profile(true);
    check(lp::evaluate(lp::initialState(0), *body, true).empty(), "publication probe unexpectedly projects outputs");
    {
        // Record a coalesced result for the same projection while the actor
        // already owns a ready-list node. A first publication must additionally
        // allocate that node. A new projection token would discard it.
        lp::Deferred calibration({.calculationPaused = true});
        check(calibration.addActor(1, lp::initialState(0)) && calibration.requestProjection(1, body, true, 40, 0ms),
              "publication allocation calibration failed");
        calibration.setCalculationPaused(false);
        check(calibration.waitIdle(5s) && calibration.stats().results == 1, "publication calibration has no retained node");
        calibration.setCalculationPaused(true);
        check(calibration.enqueue(1, command(1), 0ms), "coalesced publication calibration failed");
        eventually([&] { return calibration.stats().inFlight == 1; });
        worker_fault::knownCount = 0;
        worker_fault::recordSizes = true;
        calibration.setCalculationPaused(false);
        check(calibration.waitIdle(5s), "publication allocation calibration did not finish");
        worker_fault::recordSizes = false;
        check(worker_fault::knownCount.load() != 0 && worker_fault::knownCount.load() < worker_fault::knownSizes.size(),
              "publication allocation calibration was incomplete");
    }
    lp::Deferred queue({.calculationPaused = true});
    constexpr std::uint32_t actors = 4096; // Actual supported bound, not a deque allocation assumption.
    const auto action = command(1);
    for (std::uint32_t id = 1; id <= actors; ++id)
        check(queue.addActor(id, lp::initialState(0), true, id + 0x10000) && queue.enqueue(id, action, 0ms) &&
              queue.requestProjection(id, body, true, 40, 0ms), "publication probe preparation failed");
    eventually([&] { return queue.stats().inFlight == 1; });
    worker_fault::Scope faults(false, true);
    queue.setCalculationPaused(false);
    eventually([] { return worker_fault::failures.load() != 0; });
    check(!queue.waitIdle(150ms), "failed ready publication incorrectly reports idle");
    auto expected = lp::initialState(0); std::optional<lp::SurvivalSample> held;
    reference(expected, held, action);
    const auto partial = queue.snapshot();
    check(partial.actors.size() == actors, "publication failure lost registered actors");
    bool retained{};
    for (const auto& actor : partial.actors) {
        check(actor.committedSequence + actor.pending.size() == 1, "ready allocation failure partially committed a command");
        if (actor.pending.empty()) same(actor.state, expected);
        else { retained = true; same(actor.state, lp::initialState(0)); }
    }
    check(retained, "publication fault did not retain a pending transaction");
    faults.release();
    check(queue.waitIdle(10s), "ready publication did not recover after allocator fault removal");
    const auto complete = queue.snapshot();
    for (const auto& actor : complete.actors) {
        check(actor.pending.empty() && actor.committedSequence == 1, "publication recovery lost or duplicated a command");
        same(actor.state, expected);
    }
    const auto values = queue.takeResults(actors + 1);
    check(values.size() == actors && queue.takeResults(1).empty(), "publication recovery lost or duplicated ready actors");
    for (const auto& value : values) check(value.token == 40 && value.morphs.empty(), "publication recovery corrupted empty projections");
}

void selectionReversalSuppressesOldProjection() {
    const auto body = profile();
    constexpr lp::ActorId companion = 20, blocker = 21;
    const auto first = command(1), second = command(1.25);
    auto cutoff = command(1.5);
    cutoff.kind = lp::CommandKind::pause;
    const auto resume = command(3);
    auto prefix = lp::initialState(0);
    std::optional<lp::SurvivalSample> held;
    reference(prefix, held, first);
    auto expected = prefix;
    reference(expected, held, second);
    reference(expected, held, cutoff);
    const auto gap = resume.day - cutoff.day;
    expected.day = expected.nutrition.day = resume.day;
    expected.quotaDay = 3;
    for (auto& region : expected.regions) region.lastActiveDay += gap;
    const auto earlyMorphs = lp::evaluate(prefix, *body, true);
    const auto resumedMorphs = lp::evaluate(expected, *body, true);
    check(earlyMorphs != resumedMorphs, "Selection reversal needs a visibly different retained prefix");

    {
        // Learn the single-morph worker allocations, including a ready node.
        // The blocking actor has an output workspace far larger than any of these.
        lp::Deferred calibration({.batchEvents = 1, .calculationPaused = true});
        check(calibration.addActor(companion, lp::initialState(0)) &&
              calibration.requestProjection(companion, body, true, 51, 60s) &&
              calibration.enqueue(companion, first, 0ms), "Selection reversal allocation calibration setup");
        eventually([&] { return calibration.stats().inFlight == 1; });
        worker_fault::knownCount = 0;
        worker_fault::recordSizes = true;
        calibration.setCalculationPaused(false);
        const bool settled = calibration.waitIdle(5s);
        worker_fault::recordSizes = false;
        check(settled && worker_fault::knownCount > 0 && calibration.stats().results == 1,
              "Selection reversal allocation calibration did not publish");
    }
    lp::Profile large;
    large.id = "selection-reversal-blocker";
    for (unsigned index = 0; index < 127; ++index) {
        auto morph = body->morphs.front();
        morph.name = "Blocker" + std::to_string(index);
        large.morphs.push_back(std::move(morph));
    }
    lp::compileProfile(large);
    const auto blockerBody = std::make_shared<const lp::Profile>(std::move(large));
    lp::DeferredCheckpoint restored;
    bool livePrefixPublished{}, restoredPrefixPublished{};
    for (const bool reload : {false, true}) {
        lp::Deferred queue({.batchEvents = 1, .calculationPaused = true});
        if (reload) {
            // Hold an old generation until both restored jobs have their
            // projections. Restoring schedules the companion's first prefix.
            constexpr lp::ActorId oldGeneration = 1;
            check(queue.addActor(oldGeneration, lp::initialState(0)) &&
                  queue.enqueue(oldGeneration, first, 0ms), "Restore gate setup");
            eventually([&] { return queue.stats().inFlight == 1; });
            check(queue.restore(restored) && queue.requestProjection(companion, body, true, 51, 0ms) &&
                  queue.requestProjection(blocker, blockerBody, true, 52, 0ms),
                  "Selection reversal did not restore its pending prefix");
        } else {
            check(queue.addActor(companion, lp::initialState(0)) && queue.addActor(blocker, lp::initialState(0)) &&
                  queue.requestProjection(companion, body, true, 51, 60s) && queue.enqueue(companion, first, 0ms),
                  "Live selection reversal setup");
            eventually([&] { return queue.stats().inFlight == 1; });
            // The independent projection is due before the companion's
            // second batch. Its allocator gate gives a deterministic read point.
            check(queue.requestProjection(blocker, blockerBody, true, 52, 0ms) &&
                  queue.enqueue(companion, second, 0ms) && queue.setActive(companion, false, cutoff, 0ms) &&
                  queue.setActive(companion, true, resume, 0ms), "Live selection reversal admission");
            check(lp::decodeDeferred(lp::encodeDeferred(queue.snapshot()), restored),
                  "Could not save the still-pending selection reversal");
        }
        check(queue.setServiceClass(companion, lp::ServiceClass::companion), "Assign the companion publication lane");
        worker_fault::Scope fault(true, true);
        queue.setCalculationPaused(false);
        eventually([] { return worker_fault::entered.load(); });
        const auto mid = queue.snapshot();
        const auto& actor = mid.actors.front();
        check(actor.id == companion && actor.committedSequence == 1 && actor.pending.size() == 3 &&
              actor.pending[1].kind == lp::CommandKind::pause && actor.pending[2].kind == lp::CommandKind::resume,
              "Blocker did not stop the worker between the old prefix and its selection barriers");
        const auto early = queue.takeResults(1);
        if (!early.empty())
            check(early[0].id == companion && early[0].token == 51 && early[0].morphs == earlyMorphs,
                  "Expected the stale companion prefix at the deterministic read point");
        (reload ? restoredPrefixPublished : livePrefixPublished) = !early.empty();
        fault.release();

        check(queue.waitIdle(5s), "Selection reversal did not settle");
        const auto final = queue.snapshot().actors.front();
        check(final.id == companion && final.active && final.admissionActive && final.committedSequence == 4 &&
              final.pending.empty(), "Selection reversal lost or duplicated admitted work");
        same(final.state, expected);
        const auto results = queue.takeResults(2);
        const auto current = std::ranges::find(results, companion, &lp::DeferredResult::id);
        check(results.size() == 2 && current != results.end() && current->token == 51 &&
              current->morphs == resumedMorphs &&
              std::ranges::find(results, blocker, &lp::DeferredResult::id) != results.end(),
              "Selection reversal did not publish the final companion and independent results");
    }
    check(!livePrefixPublished && !restoredPrefixPublished,
          livePrefixPublished && restoredPrefixPublished ? "Live and restored pre-OFF prefixes republished after ON" :
          livePrefixPublished ? "Live pre-OFF prefix republished after ON" : "Restored pre-OFF prefix republished after ON");
}

void takeResultsFailure() {
    const auto body = profile();
    lp::Deferred queue;
    {
        worker_fault::Scope faults(false, false, true);
        const auto empty = queue.takeResults(32);
        faults.release();
        check(empty.empty() && !worker_fault::failures.load(), "idle polling tried to allocate a result batch");
    }
    check(queue.addActor(20, lp::initialState(0), true, 7) && queue.enqueue(20, command(1), 0ms) &&
          queue.requestProjection(20, body, true, 50, 0ms) && queue.waitIdle(5s), "readback fault preparation failed");
    const auto before = queue.snapshot();
    worker_fault::Scope faults(false, false, true);
    const auto refused = queue.takeResults(1);
    const auto held = queue.stats();
    faults.release();
    check(worker_fault::failures.load() != 0 && refused.empty() && held.results == 1,
          "takeResults allocation refusal lost the cached ready result");
    check(lp::encodeDeferred(queue.snapshot()) == lp::encodeDeferred(before), "takeResults allocation refusal changed physiology");
    const auto recovered = queue.takeResults(1);
    check(recovered.size() == 1 && recovered[0].token == 50 &&
          recovered[0].morphs == lp::evaluate(before.actors[0].state, *body, true) && queue.takeResults(1).empty(),
          "takeResults did not return the exact retained result once after allocator recovery");
}
} // namespace lp::test::faults
