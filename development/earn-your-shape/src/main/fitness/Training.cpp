#include "fitness/Training.hpp"
#include "common/Validation.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace lp {
using detail::require;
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

Regions activityCoefficients(const Activity& activity) noexcept {
    Regions result{};
    for (std::size_t i = 0; i < regionCount; ++i)
        result[i] = activity.scale * activity.weights[i];
    return result;
}

namespace fitness {
bool validRegions(const RegionStates& regions, double day) noexcept
{
    for (const auto& region : regions) {
        if (!std::isfinite(region.condition) || region.condition < -1.0 || region.condition > 1.0 ||
            !nonnegativeFinite(region.lastActiveDay) || region.lastActiveDay > day ||
            !nonnegativeFinite(region.dailyLoad)) {
            return false;
        }
    }
    return true;
}

void advanceRegions(RegionStates& regions, double from, double day, bool resetDaily, const Rules& rules)
{
    for (std::size_t i = 0; i < regionCount; ++i) {
        auto& region = regions[i];
        const double decayStart = std::max(from, region.lastActiveDay + rules.graceDays);
        if (day > decayStart) {
            region.condition = std::clamp(
                -1.0 + (region.condition + 1.0) * attenuation(rules.decay[i], day - decayStart),
                -1.0, 1.0);
        }
        if (resetDaily) {
            region.dailyLoad = 0.0;
        }
    }
}

void applyDeficit(RegionStates& regions, double days, const Rules& rules)
{
    if (days <= 0.0) return;
    for (std::size_t i = 0; i < regionCount; ++i) {
        auto& region = regions[i];
        if (rules.decay[i] == 0.0) continue;
        region.condition = std::clamp(-1.0 + (region.condition + 1.0) *
            attenuation(rules.decay[i], 2.0 * days), -1.0, 1.0);
    }
}

void applyLoad(RegionStates& regions, double day, double units, const Regions& weights,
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
        auto& region = regions[i];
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
        region.lastActiveDay = day;
    }
}
} // namespace fitness
} // namespace lp
