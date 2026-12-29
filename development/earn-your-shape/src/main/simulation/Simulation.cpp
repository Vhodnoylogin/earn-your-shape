#include "simulation/Simulation.hpp"

namespace lp {
State simulate(const State& state, double day, const Rules& rules,
    const NutritionRules& nutrition, const SurvivalSample& previous,
    const SurvivalSample& current, const Action& action, StepEffects* effects)
{
    auto next = advance(state, day, rules);
    const auto [reserve, deficit] = hunger::advanceInterval(state.nutrition, state.day, day, nutrition, previous);
    next.nutrition = reserve;
    fitness::applyDeficit(next, deficit, rules);
    const auto source = nutritionSource(nutrition, current);
    if (effects) *effects = {next, deficit, 0.0};

    if (const auto* exercise = std::get_if<Exercise>(&action)) {
        const auto& activity = exercise->activity;
        const auto gainScale = hunger::gainScale(reserve, source, current);
        fitness::applyLoad(next, next.day, exercise->units * activity.scale, activity.weights, rules, gainScale, activity.muscles);
        const auto energy = exercise->units * activity.energyPerUnit;
        hunger::applyEnergy(next.nutrition, energy, nutrition, source);
        if (effects && nutritionActive(source)) effects->energyPortions = energy;
    } else if (const auto* meal = std::get_if<Meal>(&action)) {
        hunger::applyMeal(next.nutrition, meal->portions, nutrition, source, current);
    }
    return next;
}
} // namespace lp
