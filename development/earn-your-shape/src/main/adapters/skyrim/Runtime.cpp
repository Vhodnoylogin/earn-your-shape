#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
std::chrono::milliseconds Runtime::Impl::delay() const {
    return std::chrono::milliseconds{static_cast<std::int64_t>(config->settings.scheduling.computeDelaySeconds * 1000)};
}

bool Runtime::Impl::selectedActor(RE::Actor* actor) const {
    return config->settings.enabled && selected(config->settings.actors,
        actor->GetFormID() == playerID, actor->IsPlayerTeammate());
}

void Runtime::Impl::warnBackpressure() {
    ++backpressure;
    if (Clock::now() - lastWarning < std::chrono::seconds(10)) return;
    lastWarning = Clock::now();
    SKSE::log::warn("Deferred backpressure ({} refusals, {} movement intervals not admitted); accepted events retained",
        backpressure, refusedMovement);
}

void Runtime::Impl::tick(std::uint64_t epoch, Clock::time_point queued) {
    if (!ready && !starting && !tryInitialVRWorld(epoch)) return;
    std::scoped_lock lock(mutex);
    if (generation != epoch || (!ready && !starting) || !config) return;
    const auto now = Clock::now();
    if (starting && (paused() || !RE::PlayerCharacter::GetSingleton() ||
        !RE::PlayerCharacter::GetSingleton()->Is3DLoaded())) return;
    const auto raw = gameDay();
    const auto previousOffset = sessionClock.offset();
    const auto sample = sessionClock.observe(raw);
    if (!sample) return;
    if (previousOffset != sessionClock.offset()) {
        ++motionEpoch;
        SKSE::log::info("Rebased game calendar at {} on simulation day {}", raw, *sample);
    }
    if (starting) startSession();
    if (!ready) return;
    const auto day = sessionClock.day();
    const auto& scheduling = config->settings.scheduling;
    const bool isPaused = paused();
    drainObservations(scheduling.captureActorsPerTick, scheduling.captureBudgetMilliseconds, day);
    if (isPaused) { if (!wasPaused) ++motionEpoch; wasPaused = true; return; }
    wasPaused = false;
    if (now - lastCapture >= std::chrono::duration<double>(config->settings.tickSeconds)) {
        lastCapture = now;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) observeMovementAvailability(playerID, nullptr);
        capture(player, day, now);
        double started = milliseconds();
        const auto passBudget = scheduling.captureBudgetMilliseconds / 3.0;
        const auto companionChecks = std::min(scheduling.captureActorsPerTick, companions.size());
        for (std::size_t i = 0; i < companionChecks && !companions.empty() && milliseconds()-started < passBudget; ++i) {
            auto next = companions.upper_bound(companionCursor);
            if (next == companions.end()) next = companions.begin();
            const auto id = *next; companionCursor = id;
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            observeMovementAvailability(id, actor);
            if (actor) {
                observeRole(id, views.at(id), actor->IsPlayerTeammate());
                if (actor->Is3DLoaded()) capture(actor, day, now);
            }
        }
        started = milliseconds();
        // Reconcile known actors too: dismissed companions and unloaded clears
        // must not depend on remaining in the engine's high-process list.
        const auto checks = std::min(scheduling.captureActorsPerTick, tracked.size());
        for (std::size_t i = 0; i < checks && !tracked.empty() &&
            milliseconds()-started < passBudget; ++i) {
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
                calculation.removeActor(id); applications.remove(id); views.erase(id); companions.erase(id);
                tracked[index] = tracked.back(); tracked.pop_back(); continue;
            }
            const auto state = calculation.state(id);
            if (actor && !state && !selectedActor(actor) &&
                view.clearedRoot && view.clearedRoot == actor->Get3D()) {
                applications.remove(id); views.erase(id); companions.erase(id);
                tracked[index] = tracked.back(); tracked.pop_back(); continue;
            }
            if (actor) observeRole(id, view, actor->IsPlayerTeammate());
            const auto policy = actor ? eligibility(actor, state.has_value(), *config) :
                unresolvedEligibility(config->settings, id, view.companion, state && state->active);
            transition(id, view, policy, day);
            if (actor && actor->Is3DLoaded()) capture(actor, day, now);
        }
        {
            // Independent discovery budget: a large known registry cannot
            // consume every slot and permanently starve new high actors.
            started = milliseconds();
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                const auto count = lists->highActorHandles.size();
                for (std::size_t i = 0; i < scheduling.captureActorsPerTick && i < count &&
                    milliseconds()-started < passBudget; ++i) {
                    highCursor %= count;
                    const auto actor = lists->highActorHandles[static_cast<std::uint32_t>(highCursor++)].get();
                    if (actor && actor->GetFormID() != playerID) capture(actor.get(), day, now);
                }
            }
        }
    }
    publishResults(scheduling.captureActorsPerTick);
    if (!skee.available()) return;
    // Dispatch latency is only a load hint. Postpone optional model refreshes
    // after a delayed game task, but allow progress after at most 10 seconds.
    if (now - queued > std::chrono::milliseconds(50) && now - lastApplication < std::chrono::seconds(10)) return;
    const auto drained = applications.drain(scheduling.maxApplyPerTick, scheduling.captureActorsPerTick,
        scheduling.applyBudgetMilliseconds, milliseconds, [this](const auto& r) { return apply(r); });
    if (drained.applied) lastApplication = Clock::now();
}
namespace {
const std::filesystem::path configPath = "Data/SKSE/Plugins/LivingPhysique";
} // namespace
Runtime::Runtime() : impl_(std::make_unique<Impl>()) {}
Runtime::~Runtime() = default;
Runtime& Runtime::get() { static auto* runtime = new Runtime; return *runtime; }
bool Runtime::configure() {
    try {
        auto candidate = std::make_shared<const Configuration>(loadConfiguration(configPath));
        std::scoped_lock lock(impl_->mutex);
        if (!impl_->replaceConfiguration(candidate)) return false;
        impl_->fileConfig = std::move(candidate);
        impl_->menu.useFile();
        return true;
    } catch (const std::exception& e) {
        SKSE::log::error("Configuration rejected; previous retained: {}", e.what()); return false;
    }
}
void Runtime::connect() {
    std::scoped_lock lock(impl_->mutex);
    SKSE::log::info("RaceMenu BodyMorph v4/v5 {}", impl_->skee.connect() ? "connected" : "unavailable");
}
void Runtime::startTimer() {
    if (impl_->timerStarted.exchange(true)) return;
    RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESHitEvent>(this);
    RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESEquipEvent>(this);
    RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESSwitchRaceCompleteEvent>(this);
    if (REL::Module::IsVR()) {
        if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&impl_->vrMenus);
    }
    impl_->timer = std::jthread([this](std::stop_token stop) {
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if ((!impl_->ready && !impl_->starting && !impl_->vrMenus.startup.pending()) ||
                impl_->pending.exchange(true)) continue;
            const auto epoch = impl_->generation.load();
            const auto queued = Clock::now();
            SKSE::GetTaskInterface()->AddTask([this, epoch, queued] {
                impl_->pending = false;
                if (epoch == impl_->generation) impl_->tick(epoch, queued);
            });
        }
    });
}
void Runtime::queueReload() {
    const auto epoch = impl_->generation.load();
    SKSE::GetTaskInterface()->AddTask([this, epoch] { if (epoch == impl_->generation) configure(); });
}
} // namespace lp
