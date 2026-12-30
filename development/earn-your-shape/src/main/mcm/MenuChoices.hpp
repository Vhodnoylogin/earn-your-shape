#pragma once
#include "config/Config.hpp"
#include "mcm/ActorScope.hpp"
#include "mcm/Balance.hpp"
#include "mcm/ModeSelection.hpp"
#include "mcm/TravelSelection.hpp"

namespace lp {
// Staged independently of the running simulation. A caller commits the
// selection only after any required eligibility transition succeeds.
struct MenuChoices {
    Balance balance;
    NutritionSelection nutrition;
    std::optional<ActorScope> scope;
    std::optional<std::uint8_t> travel;

    void useFile() noexcept {
        balance = {};
        nutrition.useFile();
        scope.reset();
        travel.reset();
    }

    std::shared_ptr<const Configuration> resolve(const std::shared_ptr<const Configuration>& current,
                                                  const std::shared_ptr<const Configuration>& file) const {
        const auto mode = nutrition.overrideMode().value_or(file->settings.nutrition.mode);
        const auto actors = scope ? actorsFor(*scope) : file->settings.actors;
        const auto& old = current->settings.actors;
        const auto percent = travel.value_or(file->settings.travelInactivityPercent);
        if (mode == current->settings.nutrition.mode && actors == old &&
            percent == current->settings.travelInactivityPercent) return current;
        if (!scope && !nutrition.overrideMode() && !travel) return file;
        auto result = std::make_shared<Configuration>(*file);
        result->settings.nutrition.mode = mode;
        result->settings.actors = actors;
        result->settings.travelInactivityPercent = percent;
        return result;
    }
};
} // namespace lp
