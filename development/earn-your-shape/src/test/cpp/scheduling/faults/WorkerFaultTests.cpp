#include "morphs/Projection.hpp"
#include "Cases.hpp"
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string_view>

namespace lp::test::faults {
void sustainedProjectionFailure() {
    const auto body = profile();
    lp::Deferred queue({.calculationPaused = true});
    check(queue.addActor(20, lp::initialState(0), true, 7), "fault actor registration failed");
    const auto first = command(1);
    check(queue.requestProjection(20, body, true, 10, 0ms) && queue.enqueue(20, first, 0ms), "fault work preparation failed");
    eventually([&] { return queue.stats().inFlight == 1; });
    const auto retained = lp::encodeDeferred(queue.snapshot());
    worker_fault::Scope faults;
    queue.setCalculationPaused(false);
    // allocation() reserves an index before taking the clock reading. Wait for
    // the release of the second timestamp itself, not the earlier counter.
    eventually([] { return worker_fault::secondFailure.load(std::memory_order_acquire) != 0; });
    const auto interval = worker_fault::secondFailure.load() - worker_fault::firstFailure.load();
    check(interval >= std::chrono::duration_cast<std::chrono::nanoseconds>(95ms).count(),
          "worker retries allocation failure without the bounded cooldown");
    check(!queue.waitIdle(250ms), "pending failed work incorrectly reports idle");
    check(worker_fault::failures.load() <= 8, "sustained allocation failure caused a tight retry loop");
    check(lp::encodeDeferred(queue.snapshot()) == retained && queue.takeResults(1).empty(),
          "failed projection partially consumed or published the admitted prefix");
    faults.release();
    auto expected = lp::initialState(0); std::optional<lp::SurvivalSample> held;
    reference(expected, held, first);
    result(queue, expected, body, 10, 1);
    const auto completed = queue.stats().jobs;
    std::this_thread::sleep_for(150ms);
    check(queue.stats().jobs == completed, "worker kept retrying after successful recovery");
}

void concurrentOrdinaryAdmission() {
    const auto body = profile();
    lp::Deferred queue({.calculationPaused = true});
    check(queue.addActor(20, lp::initialState(0), true, 7) &&
          queue.addActor(21, lp::initialState(0), true, 8), "parallel actors registration failed");
    const auto first = command(1), ordinary = command(2);
    auto second = command(1.25);
    second.kind = lp::CommandKind::food; second.units = 2;
    check(queue.requestProjection(20, body, true, 20, 0ms) && queue.enqueue(20, first, 0ms), "parallel preparation failed");
    eventually([&] { return queue.stats().inFlight == 1; });
    worker_fault::Scope faults(true);
    queue.setCalculationPaused(false);
    eventually([] { return worker_fault::entered.load(); });
    // With prefix capacity reserved by production, this gate is inside numeric
    // projection outside the mutex. Producers can install a competing due node.
    check(queue.enqueue(20, second, 0ms) && queue.enqueue(21, ordinary, 0ms),
          "producer could not append food/independent activity during a failing in-flight projection");
    const auto before = queue.snapshot();
    check(before.actors[0].pending.size() == 2 && before.actors[0].committedSequence == 0,
          "parallel admission changed the still-uncommitted prefix");
    faults.release();
    check(queue.waitIdle(5s), "parallel recovery failed to drain");
    auto expected = lp::initialState(0), other = expected;
    std::optional<lp::SurvivalSample> held, otherHeld;
    reference(expected, held, first); reference(expected, held, second); reference(other, otherHeld, ordinary);
    same(queue.state(20)->state, expected); same(queue.state(21)->state, other);
    const auto after = queue.snapshot();
    check(after.actors[0].committedSequence == 2 && after.actors[1].committedSequence == 1 && queue.stats().pending == 0,
          "retained/producer schedule merge lost or repeated accepted work");
    const auto values = queue.takeResults(8);
    check(values.size() == 1 && values[0].id == 20 && values[0].token == 20 &&
          values[0].morphs == lp::evaluate(expected, *body, true), "parallel recovery published stale projection");
}

void cancellationAndRenewal() {
    const auto body = profile();
    for (const bool renew : {false, true}) {
        lp::Deferred queue({.calculationPaused = true});
        check(queue.addActor(20, lp::initialState(0), true, 7), "cancel actor registration failed");
        const auto first = command(1);
        check(queue.requestProjection(20, body, true, 30, 0ms) && queue.enqueue(20, first, 0ms), "cancel preparation failed");
        eventually([&] { return queue.stats().inFlight == 1; });
        const auto oldIncarnation = queue.state(20)->incarnation;
        const auto oldStale = queue.stats().stale;
        worker_fault::Scope faults(true);
        queue.setCalculationPaused(false);
        eventually([] { return worker_fault::entered.load(); });
        auto expected = lp::initialState(renew ? 0 : 10);
        std::optional<lp::SurvivalSample> held;
        if (renew) {
            check(queue.renewActor(20), "renew during a failing projection was refused");
            reference(expected, held, first);
        } else {
            lp::ActorCheckpoint replacement;
            replacement.id = 20; replacement.baseId = 9; replacement.state = expected; replacement.pauseDay = 10;
            const auto fresh = command(10.25);
            replacement.pending.push_back(fresh);
            check(queue.restore(lp::DeferredCheckpoint{{replacement}}), "restore during a failing projection was refused");
            reference(expected, held, fresh);
        }
        check(queue.requestProjection(20, body, true, 31, 0ms), "new incarnation projection was refused");
        faults.release();
        result(queue, expected, body, 31, 1);
        check(queue.state(20)->incarnation > oldIncarnation && queue.stats().stale > oldStale,
              "cancelled worker node/result resurrected the older generation/incarnation");
    }
}

} // namespace lp::test::faults

int main(int argc, char** argv) {
    using namespace lp::test::faults;
    using lp::test::check;
    worker_fault::mainThread = std::this_thread::get_id();
    // A vulnerable baseline exits distinctly instead of invoking Windows crash UI.
    std::set_terminate([] { std::fputs("UNCAUGHT WORKER FAILURE\n", stderr); std::_Exit(86); });
    const std::string_view name = argc == 2 ? argv[1] : "all";
    try {
        if (name == "sustained" || name == "all") sustainedProjectionFailure();
        if (name == "parallel" || name == "all") concurrentOrdinaryAdmission();
        if (name == "cancellation" || name == "all") cancellationAndRenewal();
        if (name == "publication" || name == "all") {
            readyPublicationFailure(); selectionReversalSuppressesOldProjection();
        }
        if (name == "take-results" || name == "all") takeResultsFailure();
        if (name == "application-queue" || name == "all") {
            applicationQueueAdmissionFailure(); applicationQueueDirectHandoffFailure();
            applicationQueueDeferralFailure(); applicationQueueCallbackFailure();
        }
        check(name == "all" || name == "sustained" || name == "parallel" || name == "cancellation" ||
              name == "publication" || name == "take-results" || name == "application-queue",
              "unknown worker fault case");
        std::cout << "Worker fault recovery passed: " << name << '\n';
        return 0;
    } catch (const std::exception& error) {
        worker_fault::enabled = false; worker_fault::hold = false;
        std::cerr << "Worker fault recovery failed: " << name << ": " << error.what() << '\n';
        return 1;
    }
}
