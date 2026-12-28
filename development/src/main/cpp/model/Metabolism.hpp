#pragma once
#include "living_physique/Core.hpp"

namespace lp::detail {
double demand(NutritionSource source, const SurvivalSample& sample) noexcept;
void applyLoad(State& advanced, double units, const Regions& weights,
    const Rules& rules, double gainScale,
    const std::optional<MuscleWeights>& muscles = {});
void applyDeficit(State& advanced, double days, const Rules& rules);
} // namespace lp::detail
