#pragma once

#include "fitness/Training.hpp"
#include "hunger/Nutrition.hpp"
#include <cstdint>

namespace lp {
struct State {
    double day{};
    std::int64_t quotaDay{};
    RegionStates regions{};
    NutritionState nutrition{};
};

// Pure functions: reject invalid inputs without partially mutating state.
bool valid(const State& state) noexcept;
State initialState(double day);
State advance(const State& state, double day, const Rules& rules, double exemptDays = 0.0);
State train(const State& state, double day, double units,
            const Regions& weights, const Rules& rules);

// Pure activity-matrix adapter shared by the engine and workbench. Keep the
// multiplication order identical to the original native training contract.
State trainActivity(const State& state, double day, double units,
                    const Activity& activity, const Rules& rules);
} // namespace lp
