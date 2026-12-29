#include "fitness/Training.hpp"
#include "common/Validation.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace lp {
using detail::require;
using detail::nonnegativeFinite;
namespace {
template <class S, class F>
void forEachRegion(S& state, F visit) noexcept
{
    for (std::size_t i = 0; i < regionCount; ++i) visit(state.regions[i], i);
    if (state.muscles)
        for (std::size_t i = 0; i < muscleCount; ++i) visit((*state.muscles)[i], parentIndex(i));
}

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

void enableMuscles(TrainingState& state) noexcept
{
    if (state.muscles) return;
    auto& muscles = state.muscles.emplace();
    for (std::size_t i = 0; i < muscleCount; ++i) muscles[i] = state.regions[parentIndex(i)];
}

namespace fitness {
bool validRegions(const TrainingState& state, double day) noexcept
{
    bool ok = true;
    forEachRegion(state, [&](const RegionState& region, std::size_t) {
        if (!std::isfinite(region.condition) || region.condition < -1.0 || region.condition > 1.0 ||
            !nonnegativeFinite(region.lastActiveDay) || region.lastActiveDay > day ||
            !nonnegativeFinite(region.dailyLoad)) ok = false;
    });
    return ok;
}

void advanceRegions(TrainingState& state, double from, double day, bool resetDaily, const Rules& rules)
{
    forEachRegion(state, [&](RegionState& region, std::size_t i) {
        const double decayStart = std::max(from, region.lastActiveDay + rules.graceDays);
        if (day > decayStart) {
            region.condition = std::clamp(
                -1.0 + (region.condition + 1.0) * attenuation(rules.decay[i], day - decayStart),
                -1.0, 1.0);
        }
        if (resetDaily) {
            region.dailyLoad = 0.0;
        }
    });
}

void applyDeficit(TrainingState& advanced, double days, const Rules& rules)
{
    if (days <= 0.0) return;
    forEachRegion(advanced, [&](RegionState& region, std::size_t i) {
        if (rules.decay[i] == 0.0) return;
        region.condition = std::clamp(-1.0 + (region.condition + 1.0) *
            attenuation(rules.decay[i], 2.0 * days), -1.0, 1.0);
    });
}

void applyLoad(TrainingState& next, double day, double units, const Regions& weights,
    const Rules& rules, double gainScale, const std::optional<MuscleWeights>& muscles)
{
    require(nonnegativeFinite(units), "activity units must be finite and nonnegative");
    for (double weight : weights)
        require(nonnegativeFinite(weight), "activity weights must be finite and nonnegative");
    if (muscles) {
        for (double weight : *muscles)
            require(nonnegativeFinite(weight) && weight <= 1.0, "muscle weights must be 0..1");
        if (units > 0.0) enableMuscles(next);
    }
    const auto load = [&](RegionState& region, std::size_t i, double weight) {
        if (units == 0.0 || weight == 0.0) return;
        const double remaining = std::max(0.0, rules.dailyLimit - region.dailyLoad);
        // Cap before multiplying so finite but huge activity cannot overflow.
        const double accepted = units >= remaining / weight ? remaining : units * weight;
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
    };
    for (std::size_t i = 0; i < regionCount; ++i) load(next.regions[i], i, weights[i]);
    if (next.muscles) {
        for (std::size_t i = 0; i < muscleCount; ++i) {
            const auto parent = parentIndex(i);
            load((*next.muscles)[i], parent, muscles ? (*muscles)[i] : weights[parent]);
        }
    }
}
} // namespace fitness
} // namespace lp
