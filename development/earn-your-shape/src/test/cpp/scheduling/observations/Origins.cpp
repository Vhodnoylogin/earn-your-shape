#include "Cases.hpp"

namespace lp::test::observations {
void originProvenance() {
    const lp::ObservationOrigin human{lp::OriginState::eligible, 7, 0x13746};
    const lp::ObservationOrigin otherHuman{lp::OriginState::eligible, 8, 0x13746};
    const lp::ObservationOrigin wolf{lp::OriginState::ineligible, 7, 0xCDD84};
    check(lp::sameEligibleOrigin(human, human) && !lp::sameEligibleOrigin(wolf, wolf), "Only observed eligible human origins admit credit");
    check(!lp::eligible({}) && !lp::sameEligibleOrigin({}, human), "Unknown first-actor origin is rejected until observation");
    auto meal = food(); meal.actorOrigin = human;
    lp::ObservationInbox inbox;
    check(inbox.push(meal), "Observed human food receipt");
    const auto before = inbox.snapshot();
    check(!inbox.consumeFront([](const auto&) { return false; }) && inbox.snapshot() == before,
        "Backpressure retains the exact origin, time and FIFO");
    std::vector<lp::Observation> loaded;
    check(lp::decodeObservations(lp::encodeObservations(inbox.snapshot()), loaded) && loaded == before &&
        lp::sameEligibleOrigin(loaded[0].actorOrigin, human), "Eligible raw food survives save/load without losing provenance");
    auto action = activity(); action.actorOrigin = human;
    check(lp::decodeObservations(lp::encodeObservations(std::span{&action, 1}), loaded) && loaded[0] == action,
        "Eligible API activity survives save/load");
    {
        lp::ObservationInbox startingInbox;
        check(startingInbox.restore(before), "Restored eligible inbox exists before starting Views are rebound");
        const auto notify = [&](bool ready, bool starting, std::uint64_t callback, std::uint64_t current) {
            if (lp::mayInvalidateNotifiedOrigins(ready, starting, callback, current))
                startingInbox.invalidateOrigins(meal.actor);
        };
        notify(false, false, 4, 4); // Load staging, suspended or reverted: no active world.
        notify(false, true, 3, 4); // Callback retained from the preceding world.
        check(startingInbox.snapshot() == before, "Inactive and old-epoch notifications cannot touch a retained inbox");
        notify(false, true, 4, 4); // beginSession(false), before first startSession/tick.
        notify(false, true, 4, 4); // Delivered H-W-H notifications, still no View.
        check(lp::decodeObservations(lp::encodeObservations(startingInbox.snapshot()), loaded) &&
            !lp::sameEligibleOrigin(loaded[0].actorOrigin, human),
            "Starting-window notifications fence saved eligible credit before current human View can bind");
        check(startingInbox.restore(before), "Restore independent ready-window fixture");
        notify(true, false, 4, 4);
        check(!lp::sameEligibleOrigin(startingInbox.snapshot()[0].actorOrigin, human) &&
            !lp::mayInvalidateNotifiedOrigins(true, false, 3, 4), "Ready window still requires the current world epoch");
    }
    check(inbox.invalidateOrigins(meal.actor) == 1, "Race notification invalidates the pending participant");
    check(lp::decodeObservations(lp::encodeObservations(inbox.snapshot()), loaded) &&
        loaded[0].actorOrigin.state == lp::OriginState::invalidated && !lp::sameEligibleOrigin(loaded[0].actorOrigin, human),
        "Human-wolf-human delay and save cannot revive invalidated credit");
    unsigned credits{};
    check(inbox.consumeFront([&](const auto& receipt) { credits += lp::sameEligibleOrigin(receipt.actorOrigin, human); return true; }) &&
        credits == 0 && inbox.empty(), "Delayed stale food is acknowledged without credit after human return");
    meal.actorOrigin = wolf;
    check(!lp::sameEligibleOrigin(meal.actorOrigin, human), "Wolf-origin receipt never reclassifies from current human form");

    meal.actorOrigin = human;
    const auto remap = [](std::uint32_t& id) {
        if (!id) return true;
        if (id == 7) id = 0x03000007;
        else if (id == 0x13746) id = 0x03013746;
        else id += 0x03000000;
        return true;
    };
    check(remap(meal.actor) && remap(meal.source), "Existing receipt actor/source remap");
    lp::remapOrigin(meal.actorOrigin, remap);
    check(meal.actor == 0x03012345 && meal.source == 0x03045678 &&
        lp::sameEligibleOrigin(meal.actorOrigin, {lp::OriginState::eligible, 0x03000007, 0x03013746}),
        "Stable actor/base/race provenance follows form remapping");
    lp::remapOrigin(meal.actorOrigin, [](std::uint32_t&) { return false; });
    check(meal.actorOrigin.state == lp::OriginState::invalidated && lp::valid(meal.actorOrigin), "Missing remap invalidates instead of adopting a new actor form");

    auto blocked = hit(); blocked.actorOrigin = human; blocked.targetOrigin = otherHuman;
    inbox.clear(); check(inbox.push(blocked), "Two eligible blocked-hit participants");
    const auto blockedBefore = inbox.snapshot();
    check(!inbox.consumeFront([](const auto&) { return false; }) && inbox.snapshot() == blockedBefore &&
        inbox.pendingFor(blocked.actor) == 1 && inbox.pendingFor(blocked.target) == 1, "Blocked-hit batch refusal retains both origins atomically");
    check(inbox.invalidateOrigins(blocked.actor) == 1 && !lp::sameEligibleOrigin(inbox.snapshot()[0].actorOrigin, human) &&
        lp::sameEligibleOrigin(inbox.snapshot()[0].targetOrigin, otherHuman), "A changed attacker cannot erase the valid defender's origin");
    unsigned attackerCredits{}, defenderCredits{};
    check(inbox.consumeFront([&](const auto& receipt) {
        attackerCredits += lp::sameEligibleOrigin(receipt.actorOrigin, human);
        defenderCredits += lp::sameEligibleOrigin(receipt.targetOrigin, otherHuman); return true;
    }) && attackerCredits == 0 && defenderCredits == 1 && !inbox.pendingFor(blocked.target), "Only still-eligible participant receives one credit");
    inbox.restore(blockedBefore);
    inbox.clear(); // Runtime's existing world invalidation/revert boundary.
    check(inbox.empty() && !inbox.pendingFor(blocked.actor), "World revert cannot retain an old pending form witness");
    auto current = human;
    lp::invalidate(current); // Successful config replacement clears cached View admissibility.
    check(!lp::eligible(current) && !lp::sameEligibleOrigin(human, current), "New config needs a new safe observation; no cached eligible replay");
    current = human;
    check(lp::sameEligibleOrigin(human, current), "Refused config replacement preserves prior eligible witness");

    const auto legacy = framed("[[1,74565,0,284280,false,false,false,\"\",1,123.125]]");
    check(lp::decodeObservations(legacy, loaded) && loaded[0].actorOrigin.state == lp::OriginState::unknown &&
        !lp::sameEligibleOrigin(loaded[0].actorOrigin, human), "Legacy v1 decodes explicitly unknown rather than inventing human origin");
    const std::vector<lp::Observation> example{blocked};
    const auto encoded = lp::encodeObservations(example);
    const auto json = nlohmann::json::parse(std::string(encoded.begin() + 12, encoded.end() - 4));
    for (const auto& bad : {nlohmann::json::array({4, 7, 0x13746}), nlohmann::json::array({1, 0, 0x13746}),
            nlohmann::json::array({0, 7, 0x13746}), nlohmann::json::array({1, -1, 0x13746}),
            nlohmann::json::array({1, 7, 4294967296ULL}), nlohmann::json::array({1, 7})}) {
        auto changed = json; changed[0][10] = bad; rejected(framed(changed.dump(), lp::observationSchemaVersion));
    }
}
} // namespace lp::test::observations
