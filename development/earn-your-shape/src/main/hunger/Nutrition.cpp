#include "hunger/Nutrition.hpp"
#include "common/Validation.hpp"
#include <algorithm>
#include <cmath>

namespace lp {
using detail::require;
using detail::validDay;

double automaticPortion(const NutritionRules& rules, double weight, bool drink) noexcept
{
    const double size = std::isfinite(weight) && weight > 0 ?
        std::clamp(std::sqrt(std::min(weight, 2.0) / 0.5), 0.25, 2.0) : 1.0;
    const double units = rules.foodPortion * size * (drink ? 0.3 : 1.0);
    return units > 0 ? std::min(units, rules.maxMeal) : rules.foodPortion;
}

bool valid(const NutritionRules& rules) noexcept
{
    for (double factor : {rules.storage, rules.depletion, rules.energy, rules.influence})
        if (!(factor >= 0 && factor <= 2)) return false;
    return rules.mode >= NutritionMode::off && rules.mode <= NutritionMode::automatic &&
        std::isfinite(rules.basalPerDay) && rules.basalPerDay >= 0.001 && rules.basalPerDay <= 1000 &&
        std::isfinite(rules.reserveDays) && rules.reserveDays >= 0.01 && rules.reserveDays <= 10000 &&
        std::isfinite(rules.maxMeal) && rules.maxMeal > 0 && rules.maxMeal <= 1000 &&
        std::isfinite(rules.foodPortion) && rules.foodPortion > 0 && rules.foodPortion <= rules.maxMeal;
}
bool valid(const NutritionState& state) noexcept
{
    return validDay(state.day) && std::isfinite(state.reserve) && state.reserve >= -1 && state.reserve <= 1;
}
bool valid(const SurvivalSample& sample) noexcept
{
    return (!sample.available || sample.modeKnown) && std::isfinite(sample.hunger) &&
        sample.hunger >= 0 && sample.hunger <= 1 && std::isfinite(sample.wellFedThreshold) &&
        sample.wellFedThreshold >= 0 && sample.wellFedThreshold < 1;
}
std::string_view nutritionModeName(NutritionMode mode) noexcept
{
    switch (mode) {
    case NutritionMode::off: return "off";
    case NutritionMode::standalone: return "standalone";
    case NutritionMode::survival: return "survival";
    case NutritionMode::automatic: return "auto";
    }
    return "invalid";
}
std::string_view nutritionSourceName(NutritionSource source) noexcept
{
    switch (source) {
    case NutritionSource::off: return "off";
    case NutritionSource::standalone: return "standalone";
    case NutritionSource::survival: return "survival";
    case NutritionSource::unavailable: return "unavailable";
    }
    return "invalid";
}
NutritionSource nutritionSource(const NutritionRules& rules, const SurvivalSample& sample)
{
    require(valid(rules), "invalid nutrition rules");
    require(valid(sample), "invalid survival sample");
    switch (rules.mode) {
    case NutritionMode::off: return NutritionSource::off;
    case NutritionMode::standalone: return NutritionSource::standalone;
    case NutritionMode::survival:
        return sample.available && sample.enabled ? NutritionSource::survival : NutritionSource::unavailable;
    case NutritionMode::automatic:
        if (!sample.modeKnown) return NutritionSource::unavailable;
        return sample.enabled ? (sample.available ? NutritionSource::survival : NutritionSource::unavailable)
            : NutritionSource::standalone;
    }
    throw std::invalid_argument("invalid nutrition mode");
}

namespace {
double demand(NutritionSource source, const SurvivalSample& sample) noexcept
{
    if (source == NutritionSource::standalone) return 1.0;
    if (source != NutritionSource::survival) return 0.0;
    // Bethesda owns hunger. No second basal clock runs beside Survival.
    return std::max(0.0, sample.hunger - sample.wellFedThreshold) /
        (1.0 - sample.wellFedThreshold);
}

// With default settings a little over two days of missed meals are buffered.
// A full deficit stops gains. Time spent in deficit also costs condition,
// even for a region still inside its normal post-exercise grace period.
constexpr double buffer = 0.15;

double severity(double reserve) noexcept
{
    return std::clamp((-reserve - buffer) / (1.0 - buffer), 0.0, 1.0);
}

double deficitDays(const NutritionState& state, double from, double day, double demand, double reserveDays) noexcept
{
    const double elapsed = day - from;
    if (elapsed <= 0.0 || demand <= 0.0) return 0.0;
    // Integrate in normalized days of demand. The sloping segment starts
    // at -buffer and ends at -1. Any remaining time is at full severity.
    // Splitting an interval across ticks or a save must not change exposure.
    const double start = std::max(-1.0, state.reserve -
        demand * ((from - state.day) / reserveDays));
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

hunger::Interval hunger::advanceInterval(const NutritionState& state, double from, double day,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    require(valid(state), "invalid nutrition state");
    require(validDay(day) && from >= state.day && day >= from, "nutrition clock must be finite and monotonic");
    const auto source = nutritionSource(rules, sample);
    NutritionState next{state.reserve, day};
    const auto elapsed = day - state.day;
    const double rate = demand(source, sample);
    if (rules.depletion == 0)
        return {next, (day - from) * rate * severity(state.reserve) * rules.influence};
    const auto days = rules.reserveDays / rules.depletion;
    if (nutritionActive(source)) {
        const double loss = rate * (elapsed / days);
        next.reserve = std::clamp(state.reserve - loss, -1.0, 1.0);
    }
    return {next, deficitDays(state, from, day, rate, days) * rules.influence};
}

double hunger::gainScale(const NutritionState& state, NutritionSource source,
    const SurvivalSample& sample, double influence) noexcept
{
    return std::max(0.0, 1.0 - demand(source, sample) * severity(state.reserve) * influence);
}

NutritionState advanceNutrition(const NutritionState& state, double day,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    return hunger::advanceInterval(state, day, day, rules, sample).state;
}

void hunger::applyMeal(NutritionState& next, double portions, const NutritionRules& rules,
    NutritionSource source, const SurvivalSample& sample)
{
    require(std::isfinite(portions) && portions > 0 && portions <= rules.maxMeal,
        "food portions must be finite, positive, and at most maxMeal");
    if (source == NutritionSource::standalone ||
        (source == NutritionSource::survival && sample.hunger < sample.wellFedThreshold)) {
        // In Survival, ordinary hunger relief is entirely owned by Bethesda.
        // Only food observed below the stage-1 boundary adds body reserve.
        // This low-hunger gate does not inspect Bethesda's private hasBonus.
        next.reserve = std::clamp(next.reserve + rules.storage * portions / rules.basalPerDay / rules.reserveDays, -1.0, 1.0);
    }
}

void hunger::applyEnergy(NutritionState& next, double portions, const NutritionRules& rules,
    NutritionSource source)
{
    require(detail::nonnegativeFinite(portions), "activity energy must be finite and nonnegative");
    if (nutritionActive(source) && rules.energy > 0) {
        // Divide before multiplying and clamp against remaining reserve first,
        // so even a finite extreme integration demand cannot overflow.
        const auto remainingPortions = (next.reserve + 1.0) * rules.basalPerDay * rules.reserveDays;
        next.reserve = portions >= remainingPortions / rules.energy ? -1.0 :
            std::clamp(next.reserve - portions * rules.energy / rules.basalPerDay / rules.reserveDays, -1.0, 1.0);
    }
}

NutritionState feedNutrition(const NutritionState& state, double day, double portions,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    auto next = advanceNutrition(state, day, rules, sample);
    hunger::applyMeal(next, portions, rules, nutritionSource(rules, sample), sample);
    return next;
}

NutritionState expendNutrition(const NutritionState& state, double day, double portions,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    auto next = advanceNutrition(state, day, rules, sample);
    hunger::applyEnergy(next, portions, rules, nutritionSource(rules, sample));
    return next;
}
} // namespace lp
