#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
void Runtime::Impl::invalidate(bool discard) {
    vrMenus.startup.cancel();
    ready = false;
    starting = false;
    ++generation;
    reportedActivityOutcomes.clear();
    applications.clear();
    pendingPublication.clear();
    publicationCursor = 0;
    playerSurvival = {};
    travel = {};
    lastPlayerMeal = {};
    refreshPlayerSurvivalAfterReceipts = false;
    views.clear(); tracked.clear(); trackedCursor = highCursor = 0;
    companions.clear(); companionCursor = 0;
    if (discard) {
        calculation.clear(); inbox.clear(); loaded.reset(); loadedRecords.clear();
        sessionClock = {}; menu = {}; corrupt = runtimeFault = false;
    }
}

void Runtime::Impl::startSession() {
    try {
        config = menu.resolve(config, fileConfig);
    } catch (const std::bad_alloc&) {
        return; // Retry before any observations can enter under the wrong scope.
    }
    starting = false;
    auto checkpointDay = sessionClock.day();
    if (loaded) {
        for (const auto& actor : loaded->actors) {
            const auto tailDay = actor.pending.empty() ? actor.state.day : actor.pending.back().day;
            checkpointDay = std::max(checkpointDay, tailDay);
            if (actor.pendingPause) checkpointDay = std::max(checkpointDay, actor.pendingPause->day);
        }
        auto restored = sessionClock;
        if (!restored.restoreCheckpointDay(checkpointDay)) {
            corrupt = true;
            SKSE::log::error("Co-save is newer than game save; session disabled"); return;
        }
    }
    for (const auto& receipt : inbox.snapshot()) checkpointDay = std::max(checkpointDay, receipt.day);
    // Align against the original loaded calendar once. A tolerated actor
    // tail must not extend the allowable skew for a later raw receipt.
    if (!sessionClock.restoreCheckpointDay(checkpointDay)) {
        corrupt = runtimeFault = true;
        SKSE::log::error("Pending observation is newer than game save; session disabled"); return;
    }
    if (loaded) {
        if (!calculation.restore(*loaded)) { corrupt = true; return; }
        for (const auto& actor : loaded->actors) {
            auto& view = views[actor.id];
            view.baseId = actor.baseId; view.desired = actor.admissionActive;
            if (actor.id == playerID) calculation.setServiceClass(actor.id, ServiceClass::player);
            tracked.push_back(actor.id);
        }
        loaded.reset();
        const auto mode = config->settings.nutrition.mode;
        refreshPlayerSurvivalAfterReceipts = inbox.pendingFor(playerID) != 0 &&
            (mode == NutritionMode::survival || mode == NutritionMode::automatic);
    }
    wasPaused = false;
    lastCapture = Clock::time_point{};
    lastApplication = Clock::now();
    ready = true;
    SKSE::log::info("Deferred simulation ready: {} saved actors; player={}, companions={}, otherNPCs={}",
        tracked.size(), config->settings.actors.player,
        config->settings.actors.companions, config->settings.actors.otherNPCs);
}

bool Runtime::Impl::replaceConfiguration(std::shared_ptr<const Configuration> candidate) {
    const auto day = ready ? sessionClock.observe(gameDay()).value_or(-1) : -1;
    if (ready && day < 0) return false;
    if (config && ready && day >= 0) {
        if (travel.pending() && !admitTravel(day, paused())) return false;
        drainObservations(ObservationInbox::capacity, std::numeric_limits<double>::infinity(), day);
        if (!inbox.empty()) {
            SKSE::log::warn("Configuration reload deferred: earlier receipts still await numerical admission");
            return false;
        }
        // Ordered old-config barriers: accepted actions retain their own rules.
        for (const auto id : tracked) {
            const auto state = calculation.state(id);
            if (state && state->active && !calculation.enqueue(id, boundary(day, id), delay())) {
                warnBackpressure();
                SKSE::log::warn("Configuration reload deferred: admission queue full"); return false;
            }
        }
        std::vector<SelectionChange> changes;
        for (const auto id : tracked) {
            const auto state = calculation.state(id);
            if (!state) continue;
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            auto& view = views.at(id);
            if (actor) observeRole(id, view, actor->IsPlayerTeammate());
            const auto policy = actor ? eligibility(actor, true, *candidate) :
                unresolvedEligibility(candidate->settings, id, view.companion, state->active);
            changes.push_back({id, policy == ActorEligibility::active, boundary(day, id)});
        }
        if (!calculation.setActiveBatch(changes, delay())) {
            warnBackpressure();
            SKSE::log::warn("Configuration selection barrier refused; old settings retained"); return false;
        }
    }
    config = std::move(candidate);
    travel = {};
    ++configToken;
    for (auto& [id, view] : views) {
        view.receiptOrigin = {}; // New configuration needs a safe collection witness.
        view.force = true; view.movement.reset(); view.resultToken = 0;
        if (const auto state = calculation.state(id)) view.desired = state->active;
        if (!view.desired) {
            requestClear(id);
        } else if (ready && (id == playerID || view.handle)) {
            // A meal or hit can precede the next actor scan. Recheck bound
            // actors under the new rules here, while still on the game task.
            auto* actor = id == playerID ? RE::PlayerCharacter::GetSingleton()
                                         : RE::TESForm::LookupByID<RE::Actor>(id);
            (void)observeOrigin(actor);
        }
    }
    return true;
}
void Runtime::suspend() { std::scoped_lock lock(impl_->mutex); impl_->invalidate(true); }
void Runtime::revert() { suspend(); }
void Runtime::beginSession(bool fresh) {
    std::scoped_lock lock(impl_->mutex);
    impl_->invalidate(fresh);
    if (fresh) impl_->menu.useFile();
    // The first safe startup applies the staged override before the queue runs.
    impl_->config = impl_->fileConfig;
    impl_->starting = !impl_->corrupt;
}
} // namespace lp
