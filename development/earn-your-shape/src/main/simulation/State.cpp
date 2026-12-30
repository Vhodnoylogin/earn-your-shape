#include "simulation/State.hpp"
#include "common/Validation.hpp"
#include <cmath>

namespace lp {
using detail::require;
using detail::validDay;

bool valid(const State& state) noexcept
{
    if (!validDay(state.day) || state.quotaDay != static_cast<std::int64_t>(std::floor(state.day)) ||
        !valid(state.nutrition) || state.nutrition.day > state.day) {
        return false;
    }
    return fitness::validRegions(state, state.day);
}

State initialState(double day)
{
    require(validDay(day), "initial day must be finite, nonnegative, and below 2^63");
    State state{};
    state.day = day;
    state.quotaDay = static_cast<std::int64_t>(std::floor(day));
    state.nutrition.day = day;
    for (auto& region : state.regions) {
        region.lastActiveDay = day;
    }
    return state;
}

State advance(const State& state, double day, const Rules& rules)
{
    require(valid(state), "invalid simulation state");
    require(valid(rules), "invalid simulation rules");
    require(validDay(day) && day >= state.day, "simulation clock must be finite and monotonic");

    State next = state;
    next.day = day;
    next.quotaDay = static_cast<std::int64_t>(std::floor(day));
    fitness::advanceRegions(next, state.day, day, next.quotaDay != state.quotaDay, rules);
    return next;
}

State train(const State& state, double day, double units,
            const Regions& weights, const Rules& rules)
{
    State next = advance(state, day, rules);
    fitness::applyLoad(next, next.day, units, weights, rules, 1.0);
    return next;
}

State trainActivity(const State& state, double day, double units,
                    const Activity& activity, const Rules& rules) {
    State next = advance(state, day, rules);
    fitness::applyLoad(next, day, units * activity.scale, activity.weights, rules, 1.0, activity.muscles);
    return next;
}
} // namespace lp
