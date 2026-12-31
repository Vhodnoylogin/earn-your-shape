#include "simulation/Simulation.hpp"
#include "common/Validation.hpp"

namespace lp {
State simulate(const State& state, double day, const Rules& rules,
    const NutritionRules& nutrition, const SurvivalSample& previous,
    const SurvivalSample& current, const Action& action, StepEffects* effects)
{
    const auto* travel = std::get_if<FastTravel>(&action);
    double exemptDays{};
    if (travel) {
        detail::require(travelRate(travel->policy.inactivityPercent).has_value() &&
                        travel->days > 0 && travel->days <= day - state.day, "invalid travel interval");
        exemptDays = travel->days * ((100 - travel->policy.inactivityPercent) / 100.0);
    }
    auto next = advance(state, day, rules, exemptDays);
    const auto [reserve, deficit] = hunger::advanceInterval(state.nutrition, state.day, day, nutrition, previous);
    next.nutrition = reserve;
    fitness::applyDeficit(next.regions, deficit, rules);
    const auto source = nutritionSource(nutrition, current);
    if (effects) *effects = {next, deficit, 0.0};

    if (const auto* exercise = std::get_if<Exercise>(&action)) {
        const auto& activity = exercise->activity;
        const auto gainScale = hunger::gainScale(reserve, source, current, nutrition.influence);
        fitness::applyLoad(next.regions, next.day, exercise->units * activity.scale, activity.weights, rules, gainScale);
        const auto energy = exercise->units * activity.energyPerUnit;
        hunger::applyEnergy(next.nutrition, energy, nutrition, source);
        if (effects && nutritionActive(source)) effects->energyPortions = energy;
    } else if (travel && travel->policy.onFoot) {
        // The calendar already accounts for hunger. Only fitness gets the
        // estimated walk. A deficit still limits gains, just as for real steps.
        fitness::applyLoad(next.regions, day, travel->walkingSeconds() * travel->walk.scale,
            travel->walk.weights, rules, hunger::gainScale(reserve, source, current, nutrition.influence));
    } else if (const auto* meal = std::get_if<Meal>(&action)) {
        hunger::applyMeal(next.nutrition, meal->portions, nutrition, source, current);
    }
    return next;
}
} // namespace lp
