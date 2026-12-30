#pragma once
#include "simulation/State.hpp"
#include "fitness/FastTravel.hpp"
#include <variant>

namespace lp {
struct Exercise {
    Activity activity;
    double units;
};
struct Meal { double portions; };
using Action = std::variant<std::monostate, Exercise, Meal, FastTravel>;

struct StepEffects {
    State beforeAction;
    double deficitDays{};
    double energyPortions{};
};

// Only the previous observation owns elapsed time. The current one governs
// this event, including whether a meal is surplus in Bethesda Survival Mode.
State simulate(const State& state, double day, const Rules& rules,
    const NutritionRules& nutrition, const SurvivalSample& previous,
    const SurvivalSample& current, const Action& action = {}, StepEffects* effects = nullptr);
} // namespace lp
