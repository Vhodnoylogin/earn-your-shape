#include "RuntimeImpl.hpp"

namespace lp {

static_assert(static_cast<unsigned>(NutritionMode::off) == 0 &&
    static_cast<unsigned>(NutritionMode::standalone) == 1 &&
    static_cast<unsigned>(NutritionMode::survival) == 2 && static_cast<unsigned>(NutritionMode::automatic) == 3);
static_assert(static_cast<unsigned>(NutritionSource::off) == 0 &&
    static_cast<unsigned>(NutritionSource::standalone) == 1 &&
    static_cast<unsigned>(NutritionSource::survival) == 2 && static_cast<unsigned>(NutritionSource::unavailable) == 3);
bool Runtime::submit(std::string name, double units, RE::FormID actor) {
    const auto epoch = impl_->generation.load();
    std::scoped_lock lock(impl_->mutex);
    const auto report = [&](std::string_view outcome, bool accepted, std::string_view configured = {}) {
        if (impl_->reportedActivityOutcomes.insert(outcome).second)
            SKSE::log::info("Papyrus activity {}: actor={:08X}, name='{}', units={}, configured='{}'",
                outcome, actor, std::string_view(name).substr(0, 128), units, configured);
        return accepted;
    };
    if (!impl_->ready || !impl_->config || epoch != impl_->generation) return report("session unavailable", false);
    if (!actor) return report("missing actor", false);
    if (!std::isfinite(units) || units <= 0 || units > 10000) return report("invalid units", false);
    const auto& settings = impl_->config->settings;
    if (!settings.enabled || (actor == playerID ? !settings.actors.player : !settings.actors.companions && !settings.actors.otherNPCs))
        return report("disabled scope", false);
    const auto configured = papyrusActivityName(settings, name);
    if (configured.empty()) return report("unknown or ambiguous name", false);
    Observation receipt;
    receipt.kind = ObservationKind::activity; receipt.actor = actor;
    receipt.activity = configured; receipt.units = units; receipt.day = impl_->sessionClock.day();
    if (!impl_->stampOrigins(receipt)) return report("unavailable observed human origin", false, configured);
    if (impl_->inbox.push(std::move(receipt)))
        return report(name == configured ? "accepted" : "accepted after case folding", true, configured);
    if (impl_->inbox.size() < ObservationInbox::capacity) return report("invalid receipt", false, configured);
    impl_->warnBackpressure();
    return report("inbox full", false, configured);
}
float Runtime::condition(std::int32_t index, RE::FormID actor) {
    const auto state = impl_->calculation.state(actor);
    return state && index >= 0 && static_cast<std::size_t>(index) < regionCount ?
        static_cast<float>(state->state.regions[static_cast<std::size_t>(index)].condition) : 0;
}
float Runtime::nutritionReserve(RE::FormID actor) {
    const auto state = impl_->calculation.state(actor);
    return state ? static_cast<float>(state->state.nutrition.reserve) : 0;
}
std::string Runtime::nutritionStatus(RE::FormID actor) {
    std::scoped_lock lock(impl_->mutex);
    if (!actor || !impl_->config || !impl_->config->settings.enabled) return "off";
    if (actor != playerID) {
        const auto state = impl_->calculation.state(actor);
        if (!state || !state->active) return "off";
    }
    const auto found = impl_->views.find(actor);
    const auto companion = found == impl_->views.end() ? std::nullopt : found->second.companion;
    if (unresolvedEligibility(impl_->config->settings, actor, companion, true) != ActorEligibility::active) return "off";
    return std::string(nutritionSourceName(nutritionSource(impl_->config->settings.nutrition,
        actor == playerID ? impl_->playerSurvival : SurvivalSample{})));
}
std::int32_t Runtime::nutritionMode() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->config ? static_cast<std::int32_t>(impl_->config->settings.nutrition.mode) : -1;
}
std::int32_t Runtime::actorScope() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->config ? scopeIndex(impl_->config->settings.actors) : -1;
}
bool Runtime::queueNutritionMode(std::optional<std::int32_t> choice, bool legacyRestore) {
    if (choice && !selectedNutritionMode(*choice)) return false;
    return queueMenuChoice(MenuSetting::nutrition, choice, legacyRestore);
}
bool Runtime::queueActorScope(std::optional<std::int32_t> choice) {
    if (choice && !selectedActorScope(*choice)) return false;
    return queueMenuChoice(MenuSetting::actors, choice, false);
}
bool Runtime::queueMenuChoice(MenuSetting setting, std::optional<std::int32_t> choice, bool legacyRestore) {
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) return false;
    const auto epoch = impl_->generation.load();
    try {
        tasks->AddTask([this, epoch, setting, choice, legacyRestore] {
            std::scoped_lock lock(impl_->mutex);
            if (epoch != impl_->generation || !impl_->config || !impl_->fileConfig ||
                (!impl_->ready && !impl_->starting)) return;
            if (legacyRestore && !impl_->menu.nutrition.needsLegacyRestore()) return;
            try {
                // Reset only the requested field. Keep changes to the other
                // setting even if it was queued in the same menu session.
                auto next = impl_->menu;
                if (setting == MenuSetting::nutrition) {
                    if (choice) next.nutrition.choose(*selectedNutritionMode(*choice));
                    else next.nutrition.useFile();
                } else {
                    next.scope = choice ? selectedActorScope(*choice) : std::nullopt;
                }
                auto candidate = next.resolve(impl_->config, impl_->fileConfig);
                // Commit only after the old configuration's observations and
                // the pause/resume boundary have been admitted in order.
                if (candidate != impl_->config && !impl_->replaceConfiguration(std::move(candidate))) {
                    SKSE::log::warn("Menu choice was not applied; current configuration retained");
                    return;
                }
                impl_->menu = next;
            } catch (const std::exception& e) {
                SKSE::log::error("Menu choice rejected; current configuration retained: {}", e.what());
            }
        });
        return true;
    } catch (...) { return false; }
}
bool Runtime::hasState(RE::FormID actor) const { return actor && impl_->calculation.state(actor).has_value(); }
bool Runtime::isReady() const { std::scoped_lock lock(impl_->mutex); return impl_->ready && impl_->skee.available(); }
bool Runtime::copyReadback(RE::FormID actor, ReadbackV1& output) const {
    const std::unique_lock lock(impl_->mutex, std::try_to_lock);
    if (!lock.owns_lock() || !actor || !impl_->ready || !impl_->config) return false;

    ReadbackV1 result{};
    result.actor = actor;
    result.session = impl_->generation.load();
    result.nutritionMode = static_cast<std::uint32_t>(impl_->config->settings.nutrition.mode);
    if (impl_->skee.available()) result.flags |= ReadbackV1::ready;
    result.pendingReceipts = static_cast<std::uint32_t>(impl_->inbox.pendingFor(actor));
    if (const auto cached = impl_->calculation.state(actor)) {
        result.flags |= ReadbackV1::hasState;
        result.base = cached->baseId;
        result.incarnation = cached->incarnation;
        result.revision = cached->revision;
        result.pendingCommands = static_cast<std::uint32_t>(cached->pending);
        result.day = cached->state.day;
        result.reserve = cached->state.nutrition.reserve;
        result.nutritionDay = cached->state.nutrition.day;
        static_assert(regionCount == std::size(result.conditions));
        for (std::size_t i = 0; i < regionCount; ++i) result.conditions[i] = cached->state.regions[i].condition;
        if (cached->active) {
            result.flags |= ReadbackV1::admissionActive;
            result.nutritionSource = static_cast<std::uint32_t>(nutritionSource(impl_->config->settings.nutrition,
                actor == playerID ? impl_->playerSurvival : SurvivalSample{}));
        }
    }
    if (actor == playerID && impl_->lastPlayerMeal.count) {
        const auto& meal = impl_->lastPlayerMeal;
        result.admittedPlayerMeals = meal.count;
        result.foodForm = meal.source;
        result.foodDay = meal.day;
        result.foodHunger = meal.sample.hunger;
        result.foodThreshold = meal.sample.wellFedThreshold;
        if (meal.sample.available) result.foodFlags |= ReadbackV1::foodAvailable;
        if (meal.sample.enabled) result.foodFlags |= ReadbackV1::foodEnabled;
        if (meal.sample.modeKnown) result.foodFlags |= ReadbackV1::foodModeKnown;
    }
    output = result;
    return true;
}
} // namespace lp
