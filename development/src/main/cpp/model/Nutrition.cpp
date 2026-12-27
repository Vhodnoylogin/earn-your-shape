#include "living_physique/Core.hpp"
#include "Validation.hpp"
#include <algorithm>
#include <limits>
namespace lp {
using detail::require;
using detail::validDay;
bool valid(const NutritionRules& rules) noexcept
{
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
NutritionState advanceNutrition(const NutritionState& state, double day,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    require(valid(state), "invalid nutrition state");
    require(validDay(day) && day >= state.day, "nutrition clock must be finite and monotonic");
    const auto source = nutritionSource(rules, sample);
    NutritionState next{state.reserve, day};
    const auto elapsed = day - state.day;
    if (source == NutritionSource::standalone) {
        next.reserve = std::clamp(state.reserve - elapsed / rules.reserveDays, -1.0, 1.0);
    } else if (source == NutritionSource::survival) {
        // Survival owns hunger. Its observed hunger replaces standalone basal
        // demand, rather than applying a second hunger simulation. One sample
        // is held over this interval; missing history is not reconstructed.
        const auto deprivation = std::max(0.0, sample.hunger - sample.wellFedThreshold) /
            (1.0 - sample.wellFedThreshold);
        next.reserve = std::clamp(state.reserve - deprivation * (elapsed / rules.reserveDays), -1.0, 1.0);
    }
    return next;
}
NutritionState feedNutrition(const NutritionState& state, double day, double portions,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    require(valid(rules), "invalid nutrition rules");
    require(std::isfinite(portions) && portions > 0 && portions <= rules.maxMeal,
        "food portions must be finite, positive, and at most maxMeal");
    auto next = advanceNutrition(state, day, rules, sample);
    const auto source = nutritionSource(rules, sample);
    if (source == NutritionSource::standalone ||
        (source == NutritionSource::survival && sample.hunger < sample.wellFedThreshold)) {
        // In Survival, ordinary hunger relief is entirely owned by Bethesda.
        // Only food observed below the stage-1 boundary adds body reserve.
        // This low-hunger gate does not inspect Bethesda's private hasBonus.
        next.reserve = std::clamp(next.reserve + portions / rules.basalPerDay / rules.reserveDays, -1.0, 1.0);
    }
    return next;
}
NutritionState expendNutrition(const NutritionState& state, double day, double portions,
    const NutritionRules& rules, const SurvivalSample& sample)
{
    require(std::isfinite(portions) && portions >= 0, "activity energy must be finite and nonnegative");
    auto next = advanceNutrition(state, day, rules, sample);
    const auto source = nutritionSource(rules, sample);
    if (source == NutritionSource::standalone || source == NutritionSource::survival) {
        // Divide before multiplying and clamp against remaining reserve first,
        // so even a finite extreme integration demand cannot overflow.
        const auto remainingPortions = (next.reserve + 1.0) * rules.basalPerDay * rules.reserveDays;
        next.reserve = portions >= remainingPortions ? -1.0 :
            std::clamp(next.reserve - portions / rules.basalPerDay / rules.reserveDays, -1.0, 1.0);
    }
    return next;
}
} // namespace lp
