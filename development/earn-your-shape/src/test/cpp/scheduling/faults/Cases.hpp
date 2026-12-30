#pragma once
#include "morphs/Projection.hpp"
#include "Allocations.hpp"
#include "../Commands.hpp"
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace lp::test::faults {
inline std::shared_ptr<const lp::Profile> profile(bool empty = false) {
    lp::Profile result;
    result.id = "worker-fault";
    if (!empty) result.morphs.push_back(muscle());
    // A valid empty portable profile isolates publication from projection's
    // workspace/map allocations. It is not an advertised runtime body profile.
    lp::compileProfile(result);
    return std::make_shared<const lp::Profile>(std::move(result));
}
inline void result(lp::Deferred& queue, const lp::State& expected, const std::shared_ptr<const lp::Profile>& body,
            std::uint64_t token, std::uint64_t sequence) {
    check(queue.waitIdle(5s), "accepted work did not recover after allocator fault removal");
    const auto saved = queue.snapshot();
    check(saved.actors.size() == 1 && saved.actors[0].pending.empty() &&
          saved.actors[0].committedSequence == sequence, "recovery lost or duplicated an admitted command");
    same(saved.actors[0].state, expected);
    const auto values = queue.takeResults(8);
    check(values.size() == 1 && values[0].token == token && values[0].morphs == lp::evaluate(expected, *body, true),
          "recovery failed to publish the newest exact projection once");
    check(queue.takeResults(8).empty(), "recovery published a duplicate ready entry");
}


void readyPublicationFailure();
void selectionReversalSuppressesOldProjection();
void takeResultsFailure();
void applicationQueueAdmissionFailure();
void applicationQueueDeferralFailure();
void applicationQueueDirectHandoffFailure();
void applicationQueueCallbackFailure();
} // namespace lp::test::faults
