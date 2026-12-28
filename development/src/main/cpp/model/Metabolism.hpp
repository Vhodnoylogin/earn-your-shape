#pragma once
#include "living_physique/Core.hpp"

namespace lp::detail {
// One elapsed interval uses the previous Survival observation. Meal and
// exercise helpers below operate on that already-advanced state at its day.
struct NutritionInterval {
    NutritionState state;
    NutritionSource source;
    double demand;
};
NutritionInterval elapsedNutrition(const NutritionState& state, double day,
    const NutritionRules& rules, const SurvivalSample& previous);
void checkMeal(double portions, const NutritionRules& rules);
void checkEnergy(double portions);
void creditMeal(NutritionState& state, double portions, const NutritionRules& rules,
    NutritionSource source, const SurvivalSample& sample) noexcept;
void debitEnergy(NutritionState& state, double portions, const NutritionRules& rules,
    NutritionSource source) noexcept;
double demand(NutritionSource source, const SurvivalSample& sample) noexcept;
void applyLoad(State& advanced, double units, const Regions& weights,
    const Rules& rules, double gainScale);
void applyDeficit(State& advanced, double days, const Rules& rules);
} // namespace lp::detail
