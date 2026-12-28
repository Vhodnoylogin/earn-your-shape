#include "Cases.hpp"
#include "living_physique/MorphQueue.hpp"

namespace lp::test::faults {
void applicationQueueAdmissionFailure() {
    bool orphan{}, consumedCaller{}, completed{};
    std::size_t refusals{};
    // Sweep the actual short insertion path, including either container and the
    // optional result's default map. No STL allocation ordinal is assumed.
    for (std::size_t allowance = 0; allowance < 64; ++allowance) {
        lp::MorphQueue queue;
        lp::ApplyRequest request; request.id = 42; request.result.emplace();
        request.result->id = 42; request.result->revision = 7; request.result->token = 19;
        request.result->morphs.emplace("Probe", .75F);
        const auto expected = request.result->morphs;
        bool admitted{};
        worker_fault::Scope faults(false, false, true, allowance);
        try { admitted = queue.put(std::move(request)); } catch (const std::bad_alloc&) {}
        const auto failures = worker_fault::failures.load(); faults.release();
        if (!admitted) {
            ++refusals;
            orphan |= queue.size() != 0;
            consumedCaller |= !request.result || request.result->id != 42 || request.result->revision != 7 ||
                request.result->token != 19 || request.result->morphs != expected;
            // A refused insertion must not poison future clears for this ID.
            check(queue.put({42, std::nullopt}), "application clear retry refused after allocator recovery");
            std::size_t clears{};
            const auto drained = queue.drain(1, 8, 100, [] { return 0.0; }, [&](const auto& pending) {
                check(pending.id == 42 && !pending.result, "application clear retry payload changed");
                ++clears; return lp::ApplyDisposition::applied;
            });
            orphan |= clears != 1 || drained.applied != 1 || queue.size() != 0;
        } else {
            const auto drained = queue.drain(1, 8, 100, [] { return 0.0; }, [&](const auto& pending) {
                check(pending.id == 42 && pending.result && pending.result->revision == 7 &&
                    pending.result->token == 19 && pending.result->morphs == expected, "application result changed during admission");
                return lp::ApplyDisposition::applied;
            });
            check(drained.applied == 1 && queue.size() == 0, "admitted application result unreachable");
            if (!failures) { completed = true; break; }
        }
    }
    check(completed && refusals >= 2, "application insertion fault sweep did not cover its allocations");
    check(!orphan, "application allocation refusal left an unreachable result/clear entry");
    check(!consumedCaller, "application allocation refusal consumed the caller's retry payload");
}
void applicationQueueDeferralFailure() {
    lp::MorphQueue queue;
    check(queue.put({1, std::nullopt}) && queue.put({2, std::nullopt}) && queue.put({3, std::nullopt}), "application deferral preparation failed");
    std::array<unsigned, 4> calls{};
    bool threw{}; lp::ApplyDrain drained;
    worker_fault::Scope faults(false, false, true);
    try {
        drained = queue.drain(2, 3, 100, [] { return 0.0; }, [&](const auto& pending) {
            ++calls[pending.id];
            return pending.id == 1 ? lp::ApplyDisposition::defer : lp::ApplyDisposition::applied;
        });
    } catch (const std::bad_alloc&) { threw = true; }
    const auto failures = worker_fault::failures.load(); faults.release();
    check(!threw && !failures && drained.checked == 3 && drained.applied == 2 && queue.size() == 1 &&
        calls[1] == 1 && calls[2] == 1 && calls[3] == 1, "deferring an existing application allocated or lost the clear");
    const auto recovered = queue.drain(1, 3, 100, [] { return 0.0; }, [&](const auto& pending) {
        check(pending.id == 1 && !pending.result, "deferred application clear changed");
        ++calls[1]; return lp::ApplyDisposition::applied;
    });
    check(recovered.applied == 1 && calls[1] == 2 && queue.size() == 0, "deferred application clear did not recover exactly once");
}
void applicationQueueDirectHandoffFailure() {
    const auto payload = [](std::uint32_t id, std::uint64_t revision) {
        lp::DeferredResult value; value.id = id; value.revision = revision; value.token = 81;
        value.morphs.emplace("Probe", static_cast<float>(revision) / 10);
        return value;
    };
    {
        lp::MorphQueue queue(1);
        check(queue.put({1, std::nullopt}), "bounded handoff preparation failed");
        auto source = payload(2, 3); const auto expected = source.morphs;
        worker_fault::Scope faults(false, false, true);
        const bool accepted = queue.put(source);
        const auto failures = worker_fault::failures.load(); faults.release();
        check(!accepted && !failures && queue.size() == 1 && source.id == 2 && source.revision == 3 &&
            source.token == 81 && source.morphs == expected, "bounded handoff consumed its caller's result");
    }
    {
        lp::MorphQueue queue;
        check(queue.put({1, std::nullopt}), "clear-to-result preparation failed");
        auto source = payload(1, 4); const auto expected = source.morphs;
        worker_fault::Scope faults(false, false, true);
        const bool accepted = queue.put(source);
        const auto failures = worker_fault::failures.load(); faults.release();
        if (!accepted) {
            check(failures && source.id == 1 && source.revision == 4 && source.token == 81 && source.morphs == expected,
                "clear-to-result allocation refusal consumed caller data");
            const auto clear = queue.drain(1, 1, 100, [] { return 0.0; }, [](const auto& request) {
                check(request.id == 1 && !request.result, "failed optional construction destroyed the previous clear");
                return lp::ApplyDisposition::applied;
            });
            check(clear.applied == 1 && queue.put(source), "clear-to-result retry did not recover");
        }
        const auto applied = queue.drain(1, 1, 100, [] { return 0.0; }, [&](const auto& request) {
            check(request.id == 1 && request.result && request.result->revision == 4 &&
                request.result->morphs == expected, "safe result handoff changed payload");
            return lp::ApplyDisposition::applied;
        });
        check(applied.applied == 1 && queue.size() == 0, "safe result handoff left an unreachable payload");
    }
    {
        lp::MorphQueue queue;
        auto previous = payload(1, 5); check(queue.put(previous), "result replacement preparation failed");
        auto source = payload(1, 6); const auto expected = source.morphs;
        worker_fault::Scope faults(false, false, true);
        const bool accepted = queue.put(source);
        const auto failures = worker_fault::failures.load(); faults.release();
        check(accepted && !failures && queue.size() == 1, "replacing an existing result allocated");
        queue.drain(1, 1, 100, [] { return 0.0; }, [&](const auto& request) {
            check(request.result && request.result->revision == 6 && request.result->morphs == expected,
                "existing result replacement changed newest payload");
            return lp::ApplyDisposition::defer;
        });
        worker_fault::Scope clearFaults(false, false, true);
        const bool cleared = queue.put({1, std::nullopt});
        const auto clearFailures = worker_fault::failures.load(); clearFaults.release();
        check(cleared && !clearFailures, "scope clear replacing a result allocated");
        queue.drain(1, 1, 100, [] { return 0.0; }, [](const auto& request) {
            check(!request.result, "scope clear did not replace its old result");
            return lp::ApplyDisposition::applied;
        });
        check(queue.size() == 0, "scope clear replacement left a pending result");
    }
}
void applicationQueueCallbackFailure() {
    lp::MorphQueue queue;
    lp::DeferredResult source; source.id = 1; source.revision = 9; source.token = 99;
    source.morphs.emplace("Probe", .5F);
    check(queue.put(source) && queue.put({2, std::nullopt}), "application exception preparation failed");
    bool threw{};
    try {
        queue.drain(2, 2, 100, [] { return 0.0; }, [](const auto&) -> lp::ApplyDisposition {
            throw std::runtime_error("application provider failure");
        });
    } catch (const std::runtime_error&) { threw = true; }
    check(threw && queue.size() == 2, "application callback exception consumed the current request");
    unsigned expected = 1;
    const auto recovered = queue.drain(2, 2, 100, [] { return 0.0; }, [&](const auto& pending) {
        check(pending.id == expected++, "application exception recovery lost original order");
        if (pending.id == 1) check(pending.result && pending.result->revision == 9 && pending.result->token == 99 &&
            pending.result->morphs.at("Probe") == .5F, "application callback exception consumed its result payload");
        else check(!pending.result, "application exception recovery changed its clear payload");
        return lp::ApplyDisposition::applied;
    });
    check(recovered.applied == 2 && queue.size() == 0, "application exception recovery left pending requests");
}
} // namespace lp::test::faults
