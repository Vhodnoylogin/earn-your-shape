#include "adapters/skyrim/RuntimeImpl.hpp"
#include "mcm/ConditionPage.hpp"

namespace lp {
std::vector<std::string> Runtime::conditionPage() const {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->ready || !impl_->config) return {};
    const auto& settings = impl_->config->settings;
    if (!settings.enabled || !settings.actors.player) return {"Player disabled"};
    const auto report = impl_->calculation.report(playerID);
    if (!report) return {};
    auto rules = settings.rules;
    auto food = settings.nutrition;
    impl_->menu.balance.apply(rules, food, true);
    return describeCondition(*report, rules, food);
}
std::vector<int> Runtime::balancePage() const {
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->config) return {};
    const auto& balance = impl_->menu.balance;
    const auto values = balance.values();
    std::vector<int> page{balance.preset};
    page.insert(page.end(), values.begin(), values.end());
    return page;
}
bool Runtime::queueBalance(int index, int percent) {
    if (index == -2 && percent == 0) return queueMenuChoice(MenuSetting::balance, {}, false, index);
    if (!Balance{}.set(index, percent)) return false;
    return queueMenuChoice(MenuSetting::balance, percent, false, index);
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
std::int32_t Runtime::travelInactivityPercent() const {
    std::scoped_lock lock(impl_->mutex);
    return impl_->config ? impl_->config->settings.travelInactivityPercent : -1;
}
bool Runtime::queueTravelRate(std::optional<std::int32_t> percent) {
    if (percent && !travelRate(*percent)) return false;
    return queueMenuChoice(MenuSetting::travel, percent, false);
}
bool Runtime::queueMenuChoice(MenuSetting setting, std::optional<std::int32_t> choice, bool legacyRestore, int index) {
    auto* tasks = SKSE::GetTaskInterface();
    if (!tasks) return false;
    const auto epoch = impl_->generation.load();
    try {
        tasks->AddTask([this, epoch, setting, choice, legacyRestore, index] {
            std::scoped_lock lock(impl_->mutex);
            if (epoch != impl_->generation || !impl_->config || !impl_->fileConfig ||
                (!impl_->ready && !impl_->starting)) return;
            if (legacyRestore && !impl_->menu.nutrition.needsLegacyRestore()) return;
            try {
                // Reset only the requested field. Keep other queued choices.
                auto next = impl_->menu;
                if (setting == MenuSetting::balance) {
                    if (!choice) next.balance = {};
                    else if (!next.balance.set(index, *choice)) return;
                } else if (setting == MenuSetting::nutrition) {
                    if (choice) next.nutrition.choose(*selectedNutritionMode(*choice));
                    else next.nutrition.useFile();
                } else if (setting == MenuSetting::travel) {
                    next.travel = choice ? travelRate(*choice) : std::nullopt;
                } else {
                    next.scope = choice ? selectedActorScope(*choice) : std::nullopt;
                }
                auto candidate = next.resolve(impl_->config, impl_->fileConfig);
                // Commit only after the old configuration's observations and
                // the pause/resume boundary have been admitted in order.
                if ((candidate != impl_->config || next.balance.values() != impl_->menu.balance.values()) && !impl_->replaceConfiguration(std::move(candidate))) {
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
} // namespace lp
