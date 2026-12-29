#include "morphs/Projection.hpp"
#include "Cases.hpp"

namespace lp::test::deferred {
void foregroundReadyService(const lp::Configuration& config) {
    lp::Deferred queue({.calculationPaused = true, .reservePlayer = true});
    constexpr lp::ActorId player = lp::playerActorId, companion = 42, firstNPC = 0x1000;
    const auto body = std::make_shared<const lp::Profile>(config.profiles.at("himbo"));
    for (auto id = firstNPC; id < firstNPC + 4095; ++id)
        check(queue.addActor(id, lp::initialState(0)) && queue.requestProjection(id, body, false, 1, 0ms), "Ready NPC backlog");
    for (const auto id : {companion, player})
        check(queue.addActor(id, lp::initialState(0)) && queue.requestProjection(id, body, false, 1, 0ms), "Ready foreground behind NPCs");
    queue.setCalculationPaused(false); check(queue.waitIdle(10s), "Ready backlog settles");
    const auto checkpoint = lp::encodeDeferred(queue.snapshot());
    check(queue.setServiceClass(player, lp::ServiceClass::player) &&
        queue.setServiceClass(companion, lp::ServiceClass::companion), "Classify already-ready foreground");
    check(!queue.setServiceClass(999, lp::ServiceClass::player) &&
        !queue.setServiceClass(firstNPC, static_cast<lp::ServiceClass>(99)), "Invalid ready class refused");
    const auto first = queue.takeResults(2);
    check(first.size() == 2 && first[0].id == player && first[1].id == companion && queue.stats().results == 4095,
        "Foreground publication bypasses NPC backlog within the existing count limit");
    std::set<lp::ActorId> ordinary;
    std::uint64_t token = 1;
    for (unsigned pass = 0; pass < 12; ++pass) {
        ++token;
        check(queue.requestProjection(player, body, false, token, 0ms) &&
            queue.requestProjection(companion, body, false, token, 0ms) && queue.waitIdle(5s), "Continuous foreground publication");
        const auto result = queue.takeResults(1);
        check(result.size() == 1, "One-item publication remains bounded");
        if (result[0].id >= firstNPC) check(ordinary.insert(result[0].id).second, "Ordinary publication repeats");
    }
    check(ordinary.size() == 4 && *ordinary.begin() == firstNPC, "Ordinary publication progresses with continuous foreground");
    check(lp::encodeDeferred(queue.snapshot()) == checkpoint, "Output service never changes durable state/history");

    queue.clear();
    for (const auto id : {lp::ActorId{1}, lp::ActorId{2}, player}) {
        check(queue.addActor(id, lp::initialState(0)) && queue.requestProjection(id, body, false, 1, 0ms) && queue.waitIdle(5s), "Default FIFO source");
    }
    const auto fifo = queue.takeResults(3);
    check(fifo.size() == 3 && fifo[0].id == 1 && fifo[1].id == 2 && fifo[2].id == player,
        "Old callers retain ordinary FIFO, including player ID without a role witness");
    check(queue.setServiceClass(player, lp::ServiceClass::player) && queue.requestProjection(player, body, false, 2, 0ms) &&
        queue.requestProjection(1, body, false, 2, 0ms) && queue.waitIdle(5s), "Restoration source");
    auto saved = queue.snapshot();
    check(queue.restore(saved), "Restore resets ready role state");
    check(queue.setServiceClass(1, lp::ServiceClass::companion) && queue.setServiceClass(player, lp::ServiceClass::player), "Restore accepts fresh role witnesses");
    check(queue.requestProjection(1, body, false, 3, 0ms) && queue.requestProjection(player, body, false, 3, 0ms) && queue.waitIdle(5s), "Fresh restored results");
    const auto restored = queue.takeResults(1);
    check(restored.size() == 1 && restored[0].id == player, "Restore resets lane cursor before fresh player publication");
    check(queue.renewActor(1) && queue.removeActor(player), "Priority actor retirement");
    check(queue.takeResults(8).empty() && queue.stats().results == 0, "Retirement removes ready lane entries");
}

void invalidatedReadyDoesNotFillPublicationPass(const lp::Configuration& config) {
    lp::Deferred queue({.reservePlayer = true});
    constexpr lp::ActorId companion = 42, firstNPC = 0x1000;
    constexpr auto endNPC = firstNPC + lp::maxOrdinaryActors - 1;
    const auto body = std::make_shared<const lp::Profile>(config.profiles.at("himbo"));
    const auto addReady = [&](lp::ActorId id) {
        return queue.addActor(id, lp::initialState(0)) && queue.requestProjection(id, body, false, 1, 0ms);
    };
    for (auto id = firstNPC; id < endNPC; ++id) check(addReady(id), "Full ready population registration");
    check(addReady(companion) && addReady(lp::playerActorId) && queue.waitIdle(10s), "Full ready population did not settle");
    check(queue.setServiceClass(companion, lp::ServiceClass::companion) &&
        queue.setServiceClass(lp::playerActorId, lp::ServiceClass::player) &&
        queue.stats().results == lp::maxOrdinaryActors + 1, "Missing ready entries at capacity");

    queue.setCalculationPaused(true); // No scheduled replacement can publish during this check.
    const auto readyBefore = queue.stats().results;
    const auto boundary = command(1);
    const std::array<lp::SelectionChange, 2> refused{{{firstNPC, false, boundary}, {999, false, boundary}}};
    check(!queue.setActiveBatch(refused, 0ms) && queue.stats().results == readyBefore,
        "Refused selection leaves an already-ready result untouched");
    check(queue.requestProjection(firstNPC + 3, body, true, 2, 0ms) && queue.stats().results == readyBefore - 1,
        "Projection replacement left an obsolete ready node");
    check(queue.setActive(firstNPC + 4, false, boundary, 0ms) && queue.stats().results == readyBefore - 2,
        "Admitted pause left an obsolete ready node");
    check(queue.deferPause(firstNPC + 5, boundary, 0ms) && queue.stats().results == readyBefore - 3,
        "Durable cutoff left an obsolete ready node");

    std::vector<lp::SelectionChange> changes;
    for (auto id = firstNPC + 6; id < endNPC; ++id) changes.push_back({id, false, boundary});
    check(queue.setActiveBatch(changes, 0ms) && queue.stats().results == 5,
        "Bulk admission left obsolete ready nodes for the publication pass");
    check(queue.takeResults(0).empty() && queue.stats().results == 5, "Zero-check publication changed the ready queue");
    const auto first = queue.takeResults(3);
    check(first.size() == 3 && first[0].id == lp::playerActorId && first[1].id == companion && first[2].id == firstNPC &&
        queue.stats().results == 2, "Bounded publication changed service order or consumed too many ready nodes");
    const auto second = queue.takeResults(1);
    check(second.size() == 1 && second[0].id == firstNPC + 1 && queue.stats().results == 1,
        "A small publication pass did not retain the next ordinary result");
    const auto saved = queue.snapshot();
    check(std::count_if(saved.actors.begin(), saved.actors.end(), [](const auto& actor) { return !actor.admissionActive; }) ==
        static_cast<std::ptrdiff_t>(changes.size() + 2), "Publication invalidation changed the durable selection breakpoints");
}

void admittedPauseSuppressesInFlightPublication() {
    lp::Deferred queue({.batchEvents = 1, .calculationPaused = true});
    const auto body = profile();
    check(queue.addActor(20, lp::initialState(0)) && queue.requestProjection(20, body, true, 1, 60s) &&
        queue.enqueue(20, command(1), 0ms), "In-flight active prefix setup");
    eventually([&] { return queue.stats().inFlight == 1; });
    check(queue.setActive(20, false, command(1), 0ms), "Pause admission during in-flight prefix");
    queue.setCalculationPaused(false);
    check(queue.waitIdle(5s) && queue.stats().results == 0 && queue.takeResults(1).empty(),
        "Earlier active prefix republished after pause admission");
    const auto paused = queue.snapshot().actors.front();
    check(!paused.active && paused.committedSequence == 2 && paused.state.regions[0].condition > 0,
        "Suppressing publication lost the committed prefix or selection change");
    check(queue.setActive(20, true, command(2), 0ms) && queue.waitIdle(5s), "Resume after in-flight pause");
    const auto resumed = queue.takeResults(1);
    check(resumed.size() == 1 && resumed[0].token == 1 && resumed[0].revision == queue.state(20)->revision &&
        resumed[0].morphs == lp::evaluate(queue.state(20)->state, *body, true) &&
        queue.snapshot().actors.front().committedSequence == 3, "Resume did not publish the current committed state");
}
} // namespace lp::test::deferred
