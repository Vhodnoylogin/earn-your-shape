#include "living_physique/Simulation.hpp"
#include "Metabolism.hpp"
#include <algorithm>

namespace lp {
namespace {
// With default settings a little over two days of missed meals are buffered.
// A full deficit stops gains. Time spent in deficit also costs condition,
// even for a region still inside its normal post-exercise grace period.
constexpr double buffer = 0.15;

double severity(double reserve) noexcept
{
    return std::clamp((-reserve - buffer) / (1.0 - buffer), 0.0, 1.0);
}

double deficitDays(const State& state, double day, double demand, double reserveDays) noexcept
{
    const double elapsed = day - state.day;
    if (elapsed <= 0.0 || demand <= 0.0) return 0.0;
    // Integrate in normalized days of demand. The sloping segment starts
    // at -buffer and ends at -1. Any remaining time is at full severity.
    // Splitting an interval across ticks or a save must not change exposure.
    const double start = std::max(-1.0, state.nutrition.reserve -
        demand * ((state.day - state.nutrition.day) / reserveDays));
    const double duration = elapsed * demand;
    const double depleted = (start + 1.0) * reserveDays;
    const double crossing = std::max(0.0, (start + buffer) * reserveDays);
    if (duration <= crossing) return 0.0;
    const double ramp = std::min(duration, depleted) - crossing;
    const double end = std::max(-1.0, start - duration / reserveDays);
    return ramp * (severity(start) + severity(end)) * 0.5 +
        std::max(0.0, duration - depleted);
}
} // namespace

State simulate(const State& state, double day, const Rules& rules,
    const NutritionRules& nutrition, const SurvivalSample& previous,
    const SurvivalSample& current, const Action& action, StepEffects* effects)
{
    auto next = advance(state, day, rules);
    const auto elapsed = detail::elapsedNutrition(state.nutrition, day, nutrition, previous);
    next.nutrition = elapsed.state;
    const auto deficit = deficitDays(state, day, elapsed.demand, nutrition.reserveDays);
    detail::applyDeficit(next, deficit, rules);
    const auto source = nutritionSource(nutrition, current);
    if (effects) *effects = {next, deficit, 0.0};

    if (const auto* exercise = std::get_if<Exercise>(&action)) {
        const auto& activity = exercise->activity;
        const auto gainScale = 1.0 - detail::demand(source, current) * severity(next.nutrition.reserve);
        detail::applyLoad(next, exercise->units * activity.scale, activity.weights, rules, gainScale);
        const auto energy = exercise->units * activity.energyPerUnit;
        detail::checkEnergy(energy);
        detail::debitEnergy(next.nutrition, energy, nutrition, source);
        if (effects && nutritionActive(source)) effects->energyPortions = energy;
    } else if (const auto* meal = std::get_if<Meal>(&action)) {
        detail::checkMeal(meal->portions, nutrition);
        detail::creditMeal(next.nutrition, meal->portions, nutrition, source, current);
    }
    return next;
}
} // namespace lp
