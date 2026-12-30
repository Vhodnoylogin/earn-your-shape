#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
void Runtime::Impl::sampleCompanions(double day, Clock::time_point now, double passBudget) {
    const auto started = milliseconds();
    const auto companionChecks = std::min(config->settings.scheduling.captureActorsPerTick, companions.size());
    for (std::size_t i = 0; i < companionChecks && !companions.empty() && milliseconds() - started < passBudget; ++i) {
        auto next = companions.upper_bound(companionCursor);
        if (next == companions.end()) next = companions.begin();
        const auto id = *next;
        companionCursor = id;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
        observeMovementAvailability(id, actor);
        if (actor) {
            observeRole(id, views.at(id), actor->IsPlayerTeammate());
            if (actor->Is3DLoaded()) capture(actor, day, now);
        }
    }
}

// Forget only the transient view. A deleted actor also needs its durable
// state retired by the caller. An already cleared view has no such state.
void Runtime::Impl::forgetTracked(std::size_t index) {
    const auto id = tracked[index];
    applications.remove(id);
    views.erase(id);
    companions.erase(id);
    tracked[index] = tracked.back();
    tracked.pop_back();
}

void Runtime::Impl::reconcileTracked(double day, Clock::time_point now, double passBudget) {
    const auto started = milliseconds();
    // Reconcile known actors too: dismissed companions and unloaded clears
    // must not depend on remaining in the engine's high-process list.
    const auto checks = std::min(config->settings.scheduling.captureActorsPerTick, tracked.size());
    for (std::size_t i = 0; i < checks && !tracked.empty() &&
        milliseconds() - started < passBudget; ++i) {
        const auto index = trackedCursor++ % tracked.size();
        const auto id = tracked[index];
        if (id == playerID) continue;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
        auto& view = views.at(id);
        observeMovementAvailability(id, actor);
        if (inbox.pendingFor(id)) {
            pauseIneligiblePendingActor(id, view, actor, day);
            continue;
        }
        if (actor && actor->IsDeleted()) {
            calculation.removeActor(id);
            forgetTracked(index);
            continue;
        }
        const auto state = calculation.state(id);
        if (actor && !state && !selectedActor(actor) &&
            view.clearedRoot && view.clearedRoot == actor->Get3D()) {
            forgetTracked(index);
            continue;
        }
        if (actor) observeRole(id, view, actor->IsPlayerTeammate());
        const auto policy = actor ? eligibility(actor, state.has_value(), *config) :
            unresolvedEligibility(config->settings, id, view.companion, state && state->active);
        transition(id, view, policy, day);
        if (actor && actor->Is3DLoaded()) capture(actor, day, now);
    }
}

void Runtime::Impl::discoverActors(double day, Clock::time_point now, double passBudget) {
    // Independent discovery budget: a large known registry cannot
    // consume every slot and permanently starve new high actors.
    const auto started = milliseconds();
    if (auto* lists = RE::ProcessLists::GetSingleton()) {
        const auto count = lists->highActorHandles.size();
        for (std::size_t i = 0; i < config->settings.scheduling.captureActorsPerTick && i < count &&
            milliseconds() - started < passBudget; ++i) {
            highCursor %= count;
            const auto actor = lists->highActorHandles[static_cast<std::uint32_t>(highCursor++)].get();
            if (actor && actor->GetFormID() != playerID) capture(actor.get(), day, now);
        }
    }
}
} // namespace lp
