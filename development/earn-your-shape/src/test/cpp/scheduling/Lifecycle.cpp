#include "morphs/Projection.hpp"
#include "Lifecycle.hpp"
#include "support/Checks.hpp"
#include "Sequential.hpp"
#include "scheduling/MorphQueue.hpp"
#include "actors/ActorEligibility.hpp"
#include "scheduling/Observation.hpp"
#include "common/SessionClock.hpp"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

namespace lp::test::scheduling {
void temporaryFormSuspensionRetainsHistory()
{
    using Eligibility = lp::ActorEligibility;
    struct Case { lp::ActorEligibilityInputs input; Eligibility expected; };
    const Case cases[]{
        {{true, true, true, true, false}, Eligibility::active},
        {{true, true, true, true, true}, Eligibility::active},
        {{true, true, false, true, true}, Eligibility::suspended},
        {{true, true, false, true, false}, Eligibility::excluded},
        {{false, true, false, true, true}, Eligibility::excluded},
        {{true, false, false, true, true}, Eligibility::excluded},
        {{true, true, false, false, true}, Eligibility::excluded},
        {{true, true, true, false, true}, Eligibility::excluded},
    };
    for (const auto& test : cases)
        check(lp::actorEligibility(test.input) == test.expected, "Actor form cleanup policy");

    auto human = lp::initialState(10);
    human.regions[0].condition = 0.0175;
    human.regions[0].dailyLoad = 0.25;
    const auto profile = std::make_shared<lp::Profile>();
    profile->id = "fixture";
    lp::MorphRule arm;
    arm.name = "ArmsBiceps"; arm.above[0] = 0.2; arm.maximum = 0.2;
    profile->morphs.push_back(arm);
    const auto source = lp::evaluate(human, *profile);
    lp::Deferred simulation;
    check(simulation.addActor(42, human, true, 7), "Tracked human source registered");
    lp::DeferredCommand boundary; boundary.day = 10;
    check(simulation.setActive(42, false, boundary, std::chrono::milliseconds(0)), "Temporary form pauses training");
    check(simulation.waitIdle(std::chrono::seconds(5)), "Temporary form pause folds");
    const auto suspended = simulation.state(42);
    check(suspended && !suspended->active && lp::evaluate(suspended->state, *profile) == source,
        "Suspension retains exact human source values");
    lp::DeferredCommand activity; activity.kind = lp::CommandKind::activity;
    activity.day = 20; activity.units = 1; activity.activity.weights[0] = 1;
    check(!simulation.enqueue(42, activity, std::chrono::milliseconds(0)),
        "Suspended nonhuman form cannot train");

    lp::DeferredCheckpoint checkpoint;
    check(lp::decodeDeferred(lp::encodeDeferred(simulation.snapshot()), checkpoint), "Suspended checkpoint roundtrip");
    lp::Deferred restored;
    check(restored.restore(checkpoint), "Suspended history restored");
    // Scoped configuration reload and periodic reconciliation see a missing
    // reference at different days before the actor returns in human form.
    for (const double missingDay : {25.0, 60.0}) {
        const auto cached = restored.state(42);
        check(cached && !cached->active, "Unresolved actor must stay inactive after a previous suspension");
        const auto policy = lp::unresolvedActorEligibility(true, cached->active);
        check(policy == Eligibility::suspended, "All-NPC scope alone cannot resume an unresolved actor");
        boundary.day = missingDay;
        check(restored.setActive(42, policy == Eligibility::active, boundary, std::chrono::milliseconds(0)),
            "Keep the paused actor at the existing boundary");
        check(restored.waitIdle(std::chrono::seconds(5)), "Unresolved actor barriers settle");
        check(lp::encodeDeferred(restored.snapshot()) == lp::encodeDeferred(checkpoint),
            "No time or form changes while the prior suspension has no new witness");
    }
    boundary.day = 100;
    check(restored.setActive(42, true, boundary, std::chrono::milliseconds(0)), "Human form resumes saved history");
    check(restored.requestProjection(42, profile, false, 5, std::chrono::milliseconds(0)), "Resumed source projection");
    check(restored.waitIdle(std::chrono::seconds(5)), "Human form resume folds");
    const auto resumed = restored.state(42);
    check(resumed && resumed->active && resumed->baseId == 7 && resumed->state.day == 100 &&
        resumed->state.regions[0].condition == human.regions[0].condition &&
        resumed->state.regions[0].dailyLoad == human.regions[0].dailyLoad,
        "Beast interval preserves human condition and quota without invented development");
    const auto results = restored.takeResults(1);
    check(results.size() == 1 && results[0].morphs == source,
        "Resumed SKEE input matches the retained human source");
}

void unresolvedScopeRetainsActiveClockAndHonorsOff()
{
    using Eligibility = lp::ActorEligibility;
    check(lp::unresolvedActorEligibility(false, false) == Eligibility::excluded,
        "An inactive actor stays excluded if the new scope does not select it");
    lp::Deferred simulation;
    auto human = lp::initialState(10);
    human.regions[0].condition = 0.5;
    check(simulation.addActor(42, human, true, 7), "Register an observed active NPC");
    constexpr std::chrono::milliseconds immediate{0};
    lp::DeferredCommand boundary;
    boundary.day = 20;
    const auto whileUnresolved = lp::unresolvedActorEligibility(true, simulation.state(42)->active);
    check(whileUnresolved == Eligibility::active && simulation.setActive(42, true, boundary, immediate),
        "All-NPC scope retains an already active unresolved NPC");
    check(simulation.state(42)->state.day == 10, "No periodic activity for an unresolved active NPC");

    boundary.day = 30;
    const auto optedOut = lp::unresolvedActorEligibility(false, simulation.state(42)->active);
    check(optedOut == Eligibility::excluded && simulation.setActive(42, false, boundary, immediate),
        "An explicit scope change still pauses an unresolved active NPC");
    check(simulation.waitIdle(std::chrono::seconds(5)), "Disabled actor barriers settle");
    auto paused = simulation.state(42);
    check(paused && !paused->active && paused->state.day == 30 && paused->state.regions[0].condition < 0.5,
        "Enabled elapsed time is folded at the scope cutoff");

    boundary.day = 100;
    const auto enabledWhileUnresolved = lp::unresolvedActorEligibility(true, paused->active);
    check(enabledWhileUnresolved == Eligibility::suspended &&
        simulation.setActive(42, false, boundary, immediate) &&
        simulation.setActive(42, true, boundary, immediate),
        "Re-enabling scope requires an actual eligible observation to resume");
    check(simulation.waitIdle(std::chrono::seconds(5)), "Observed actor resumes");
    const auto resumed = simulation.state(42);
    check(resumed && resumed->active && resumed->state.day == 100 &&
        resumed->state.regions[0].condition == paused->state.regions[0].condition,
        "The interval between OFF and verified resume does not deplete form");
}
void restoredCalendarJitterDoesNotStarveReceipts()
{
    using namespace std::chrono_literals;
    constexpr double rawDay = 42;
    constexpr double checkpointDay = 42.00005;
    constexpr auto companion = lp::ActorId{42};
    lp::SessionClock beforeSave;
    check(beforeSave.observe(checkpointDay) == checkpointDay && beforeSave.observe(rawDay) == checkpointDay &&
        beforeSave.offset() == 0, "A tolerated backward calendar sample preserves the pre-save high-water day");

    lp::Deferred source({512, 2048, 8, 16, true, true});
    check(source.addActor(lp::playerActorId, lp::initialState(rawDay)), "Register jitter-test player");
    source.setServiceClass(lp::playerActorId, lp::ServiceClass::player);
    lp::DeferredCommand action;
    action.kind = lp::CommandKind::activity;
    action.day = checkpointDay;
    action.units = 1;
    action.activity.weights[0] = 1;
    action.nutrition.mode = lp::NutritionMode::standalone;
    check(source.enqueue(lp::playerActorId, action, 0ms), "Admit the player action before the calendar regresses");
    for (lp::ActorId id = companion; id < companion + 256; ++id) {
        check(source.addActor(id, lp::initialState(rawDay)), "Register jitter-test NPC");
        auto queued = action;
        if (id % 2 == 0) queued.kind = lp::CommandKind::food;
        check(source.enqueue(id, queued, 0ms), "Checkpoint retains mixed activity and food work");
    }
    source.setServiceClass(companion, lp::ServiceClass::companion);
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (source.stats().inFlight == 0 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    check(source.stats().inFlight == 1, "Take the mixed checkpoint while the source worker owns a local prefix");
    lp::DeferredCheckpoint decoded;
    check(lp::decodeDeferred(lp::encodeDeferred(source.snapshot()), decoded), "Restore the actual pending actor codec");
    check(decoded.actors.size() == 257 && decoded.actors.front().pending.back().day == checkpointDay,
        "Co-save retained the in-flight player tail and the mixed queue");

    for (const bool aligned : {false, true}) {
        lp::Deferred simulation({512, 2048, 8, 16, true, true});
        check(simulation.restore(decoded), "Restore the mixed actor queue");
        lp::SessionClock clock;
        check(clock.restoreOffset(beforeSave.offset()) && clock.observe(rawDay) == rawDay,
            "Existing co-save format stores no session high-water field");
        auto outside = clock;
        check(!outside.restoreCheckpointDay(rawDay + 0.00012) && outside.day() == rawDay && outside.offset() == 0,
            "A future receipt beyond the original tolerance cannot move the restored calendar");
        if (aligned) {
            check(clock.restoreCheckpointDay(checkpointDay) && clock.observe(rawDay + 0.00002) == checkpointDay &&
                clock.offset() == 0, "Restoring a tolerated checkpoint holds the numerical clock without rebasing the offset");
        }

        lp::ObservationInbox inbox;
        lp::Observation receipt;
        receipt.kind = lp::ObservationKind::activity;
        receipt.actor = lp::playerActorId;
        receipt.activity = "smithing";
        receipt.day = clock.day();
        auto followerReceipt = receipt;
        followerReceipt.actor = companion;
        check(inbox.push(receipt) && inbox.push(followerReceipt), "Capture both actors in the restored FIFO");
        auto consume = [&] {
            return inbox.consumeFront([&](const auto& captured) {
                auto command = action;
                command.day = std::min(clock.day(), captured.day);
                return simulation.enqueue(captured.actor, command, 0ms);
            });
        };
        if (aligned) {
            check(consume() && consume() && inbox.empty(), "Both captured actions admit at the saved high-water mark");
            simulation.setCalculationPaused(false);
            check(simulation.waitIdle(5s), "Restored worker settles the mixed prefix and both new receipts");
            const auto committed = simulation.snapshot();
            check(committed.actors[0].committedSequence == 2 && committed.actors[1].committedSequence == 2 &&
                committed.actors[0].state.day == checkpointDay && committed.actors[1].state.day == checkpointDay,
                "Admitted actions apply once without inventing elapsed game time");
        } else {
            check(!consume() && inbox.size() == 2, "The offset-only startup reproduces the stale FIFO head");
            simulation.setCalculationPaused(false);
            check(simulation.waitIdle(5s) && clock.observe(rawDay + 0.01) == rawDay + 0.01 && !consume() && inbox.size() == 2,
                "Without the high-water mark, the fixed old receipt timestamp still blocks both actors after catch-up");
        }
    }
}

void pendingReceiptDoesNotMoveDurableOffCutoff()
{
    using namespace std::chrono_literals;
    for (const bool reload : {false, true}) {
        lp::Deferred simulation({3, 4, 1, 64, true});
        lp::ObservationInbox inbox;
        auto initial = lp::initialState(0);
        initial.regions[0].condition = 0.5;
        check(simulation.addActor(0x14, initial) && simulation.addActor(42, initial), "Pending-cutoff actors");
        lp::DeferredCommand filler;
        check(simulation.enqueue(0x14, filler, 0ms), "Fill unrelated actor's ordinary queue");
        lp::DeferredCommand activity;
        activity.kind = lp::CommandKind::activity; activity.day = 2; activity.units = 1;
        activity.activity.scale = 0.1; activity.activity.weights[0] = 1;
        check(simulation.enqueue(42, activity, 0ms), "Prior companion action is already admitted");
        const lp::ObservationOrigin human{lp::OriginState::eligible, 7, 8};
        lp::Observation head; head.kind = lp::ObservationKind::activity;
        head.actor = 0x14; head.activity = "smithing"; head.units = 1; head.day = 2; head.actorOrigin = human;
        auto tail = head; tail.actor = 42; tail.day = 3;
        check(inbox.push(head) && inbox.push(tail), "Raw FIFO includes both actors");
        check(!inbox.consumeFront([&](const auto&) { return simulation.enqueue(0x14, activity, 0ms); }),
            "Unrelated pressure retains the FIFO head");
        inbox.invalidateOrigins(42); // Safely observed dismissal invalidates this participant only.
        lp::DeferredCommand cutoff; cutoff.day = 5;
        check(simulation.setActive(42, false, cutoff, 0ms), "Known dismissal admits a durable cutoff before raw receipts drain");
        cutoff.day = 9;
        check(simulation.setActive(42, false, cutoff, 0ms), "Repeated observation does not replace the first cutoff");
        auto checkpoint = simulation.snapshot();
        const auto companion = std::find_if(checkpoint.actors.begin(), checkpoint.actors.end(), [](const auto& actor) { return actor.id == 42; });
        check(companion != checkpoint.actors.end() && companion->pending.size() == 2 &&
            companion->pending.back().day == 5 && !companion->admissionActive && inbox.pendingFor(42) == 1,
            "First cutoff stays behind prior admitted work while raw FIFO remains pending");
        if (reload) {
            std::vector<lp::Observation> receipts;
            check(lp::decodeDeferred(lp::encodeDeferred(checkpoint), checkpoint) &&
                lp::decodeObservations(lp::encodeObservations(inbox.snapshot()), receipts) &&
                simulation.restore(checkpoint) && inbox.restore(receipts), "Pending cutoff and FIFO survive checkpoint replay");
        }
        simulation.setCalculationPaused(false);
        check(simulation.waitIdle(5s), "Prior actions and known cutoff settle");
        const auto paused = simulation.state(42);
        const auto expected = lp::advance(lp::trainActivity(initial, 2, 1, activity.activity, activity.rules), 5, cutoff.rules);
        check(paused && !paused->active && paused->state.day == 5 &&
            paused->state.regions[0].condition == expected.regions[0].condition, "Companion stops at the known day, preserving earlier training");
        check(inbox.consumeFront([&](const auto& receipt) {
            check(receipt.actor == 0x14 && receipt.day == 2 && lp::eligible(receipt.actorOrigin), "Other actor keeps original timestamp and origin");
            return simulation.enqueue(0x14, activity, 0ms);
        }), "Unrelated action is admitted once after pressure clears");
        check(inbox.consumeFront([&](const auto& receipt) {
            check(receipt.actor == 42 && receipt.day == 3 && !lp::eligible(receipt.actorOrigin), "Dismissed raw origin stays invalidated in FIFO order");
            return true;
        }) && inbox.empty(), "Invalidated participant is acknowledged without exercise");
        lp::DeferredCommand resume; resume.day = 10;
        check(simulation.setActive(42, true, resume, 0ms) && simulation.waitIdle(5s), "Observed return resumes after raw FIFO drains");
        const auto returned = simulation.state(42);
        check(returned && returned->active && returned->state.day == 10 &&
            returned->state.regions[0].condition == expected.regions[0].condition,
            "Disabled interval does not decay the companion after a delayed raw drain");
        const auto player = simulation.state(0x14);
        check(player && player->state.day == 2 && player->state.regions[0].condition ==
            lp::trainActivity(initial, 2, 1, activity.activity, activity.rules).regions[0].condition,
            "Player receives its own original action exactly once");
    }
}
} // namespace lp::test::scheduling
