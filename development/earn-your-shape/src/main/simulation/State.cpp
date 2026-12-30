#include "simulation/State.hpp"
#include "common/Validation.hpp"
#include <algorithm>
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
    return fitness::validRegions(state.regions, state.day);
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

State advance(const State& state, double day, const Rules& rules, double exemptDays)
{
    require(valid(state), "invalid simulation state");
    require(valid(rules), "invalid simulation rules");
    require(validDay(day) && day >= state.day, "simulation clock must be finite and monotonic");
    require(exemptDays >= 0.0 && exemptDays <= day - state.day, "invalid inactivity exemption");

    State next = state;
    next.day = day;
    next.quotaDay = static_cast<std::int64_t>(std::floor(day));
    // Move only the inactivity origin forward. This preserves the unused
    // grace on the next tick without delaying midnight, hunger or other actors.
    if (exemptDays > 0.0) {
        for (auto& region : next.regions)
            region.lastActiveDay = std::min(day, region.lastActiveDay + exemptDays);
    }
    fitness::advanceRegions(next.regions, state.day + exemptDays, day, next.quotaDay != state.quotaDay, rules);
    return next;
}

State train(const State& state, double day, double units,
            const Regions& weights, const Rules& rules)
{
    State next = advance(state, day, rules);
    fitness::applyLoad(next.regions, next.day, units, weights, rules, 1.0);
    return next;
}

State trainActivity(const State& state, double day, double units,
                    const Activity& activity, const Rules& rules) {
    return train(state, day, units * activity.scale, activity.weights, rules);
}
} // namespace lp
