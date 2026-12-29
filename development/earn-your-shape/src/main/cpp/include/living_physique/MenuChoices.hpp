#pragma once
#include "ActorScope.hpp"
#include "ModeSelection.hpp"

namespace lp {
// Staged independently of the running simulation. A caller commits the
// selection only after any required eligibility transition succeeds.
struct MenuChoices {
    NutritionSelection nutrition;
    std::optional<ActorScope> scope;

    void useFile() noexcept {
        nutrition.useFile();
        scope.reset();
    }

    std::shared_ptr<const Configuration> resolve(const std::shared_ptr<const Configuration>& current,
                                                  const std::shared_ptr<const Configuration>& file) const {
        const auto mode = nutrition.overrideMode().value_or(file->settings.nutrition.mode);
        const auto actors = scope ? actorsFor(*scope) : file->settings.actors;
        const auto& old = current->settings.actors;
        if (mode == current->settings.nutrition.mode && actors.player == old.player &&
            actors.companions == old.companions && actors.otherNPCs == old.otherNPCs) return current;
        if (!scope && !nutrition.overrideMode()) return file;
        auto result = std::make_shared<Configuration>(*file);
        result->settings.nutrition.mode = mode;
        result->settings.actors = actors;
        return result;
    }
};
} // namespace lp
