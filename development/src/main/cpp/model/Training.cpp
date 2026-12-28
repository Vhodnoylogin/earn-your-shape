#include "living_physique/Config.hpp"
#include "Validation.hpp"
#include "Metabolism.hpp"
#include <algorithm>
#include <limits>
namespace lp {
using detail::require;
using detail::validDay;
using detail::nonnegativeFinite;
namespace {
double attenuation(double rate, double interval) noexcept
{
    if (rate == 0.0 || interval == 0.0) {
        return 1.0;
    }
    if (interval > 1.0 && rate > std::numeric_limits<double>::max() / interval) {
        return 0.0;
    }
    return std::exp(-rate * interval);
}
} // namespace
bool valid(const Rules& rules) noexcept
{
    if (!nonnegativeFinite(rules.graceDays) || !nonnegativeFinite(rules.dailyLimit)) {
        return false;
    }
    for (std::size_t i = 0; i < regionCount; ++i) {
        if (!nonnegativeFinite(rules.gain[i]) || !nonnegativeFinite(rules.decay[i])) {
            return false;
        }
    }
    return true;
}
bool valid(const State& state) noexcept
{
    if (!validDay(state.day) || state.quotaDay != static_cast<std::int64_t>(std::floor(state.day)) ||
        !valid(state.nutrition) || state.nutrition.day > state.day) {
        return false;
    }
    for (const auto& region : state.regions) {
        if (!std::isfinite(region.condition) || region.condition < -1.0 || region.condition > 1.0 ||
            !nonnegativeFinite(region.lastActiveDay) || region.lastActiveDay > state.day ||
            !nonnegativeFinite(region.dailyLoad)) {
            return false;
        }
    }
    return true;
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
    for (std::size_t i = 0; i < regionCount; ++i) {
        auto& region = next.regions[i];
        const double decayStart = std::max(state.day, region.lastActiveDay + rules.graceDays);
        if (day > decayStart) {
            region.condition = std::clamp(
                -1.0 + (region.condition + 1.0) * attenuation(rules.decay[i], day - decayStart),
                -1.0, 1.0);
        }
        if (next.quotaDay != state.quotaDay) {
            region.dailyLoad = 0.0;
        }
    }
    return next;
}

void detail::applyDeficit(State& advanced, double days, const Rules& rules)
{
    if (days <= 0.0) return;
    for (std::size_t i = 0; i < regionCount; ++i) {
        auto& region = advanced.regions[i];
        if (rules.decay[i] == 0.0) continue;
        region.condition = std::clamp(-1.0 + (region.condition + 1.0) *
            attenuation(rules.decay[i], 2.0 * days), -1.0, 1.0);
    }
}

void detail::applyLoad(State& next, double units, const Regions& weights,
    const Rules& rules, double gainScale)
{
    require(nonnegativeFinite(units), "activity units must be finite and nonnegative");
    for (const double weight : weights) {
        require(nonnegativeFinite(weight), "activity weights must be finite and nonnegative");
    }
    for (std::size_t i = 0; i < regionCount; ++i) {
        if (units == 0.0 || weights[i] == 0.0) {
            continue;
        }
        auto& region = next.regions[i];
        const double remaining = std::max(0.0, rules.dailyLimit - region.dailyLoad);
        // Cap before multiplying so finite but huge activity cannot overflow.
        const double accepted = units >= remaining / weights[i]
                                    ? remaining
                                    : units * weights[i];
        if (accepted > 0.0) {
            region.dailyLoad = std::min(rules.dailyLimit, region.dailyLoad + accepted);
            if (gainScale > 0.0) {
                region.condition = std::clamp(
                    1.0 - (1.0 - region.condition) * attenuation(rules.gain[i] * gainScale, accepted),
                    -1.0, 1.0);
            }
        }
        // Positive activity preserves the grace period even after today's cap.
        region.lastActiveDay = next.day;
    }
}

State train(const State& state, double day, double units,
            const Regions& weights, const Rules& rules)
{
    State next = advance(state, day, rules);
    detail::applyLoad(next, units, weights, rules, 1.0);
    return next;
}

State trainActivity(const State& state, double day, double units,
                    const Activity& activity, const Rules& rules) {
    return train(state, day, units * activity.scale, activity.weights, rules);
}

Regions activityCoefficients(const Activity& activity) noexcept {
    Regions result{};
    for (std::size_t i = 0; i < regionCount; ++i)
        result[i] = activity.scale * activity.weights[i];
    return result;
}

} // namespace lp
