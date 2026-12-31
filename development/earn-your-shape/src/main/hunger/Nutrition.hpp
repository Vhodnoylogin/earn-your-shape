#pragma once

#include <cstdint>
#include <string_view>

namespace lp {
enum class NutritionMode : std::uint8_t { off, standalone, survival, automatic };
enum class NutritionSource : std::uint8_t { off, standalone, survival, unavailable };
constexpr bool nutritionActive(NutritionSource source) noexcept {
    return source == NutritionSource::standalone || source == NutritionSource::survival;
}
struct NutritionRules {
    NutritionMode mode{NutritionMode::off};
    double basalPerDay{3.0}; // abstract portions, not calories
    double reserveDays{14.0};
    double foodPortion{1.0}; // automatic food event portion size
    double maxMeal{8.0};
    double storage{1}, depletion{1}, energy{1}, influence{1};
    bool operator==(const NutritionRules&) const = default;
};
struct NutritionState {
    double reserve{}; // [-1,1]: negative emaciation, positive fat; zero initial form
    double day{}; // own clock; disabled/unavailable time is never charged later
};
struct SurvivalSample {
    bool available{}; // verified official globals present and finite
    bool enabled{};
    double hunger{}; // normalized [0,1], 0 fully fed, 1 maximum hunger
    double wellFedThreshold{0.08}; // normalized official stage-1 boundary
    bool modeKnown{true}; // false: provider exists, but its enabled flag cannot be verified
    bool operator==(const SurvivalSample&) const = default;
};
double automaticPortion(const NutritionRules& rules, double weight, bool drink) noexcept;
bool valid(const NutritionRules& rules) noexcept;
bool valid(const NutritionState& state) noexcept;
bool valid(const SurvivalSample& sample) noexcept;
NutritionSource nutritionSource(const NutritionRules& rules, const SurvivalSample& sample = {});
std::string_view nutritionModeName(NutritionMode mode) noexcept;
std::string_view nutritionSourceName(NutritionSource source) noexcept;
NutritionState advanceNutrition(const NutritionState& state, double day,
    const NutritionRules& rules, const SurvivalSample& sample = {});
NutritionState feedNutrition(const NutritionState& state, double day, double portions,
    const NutritionRules& rules, const SurvivalSample& sample = {});
NutritionState expendNutrition(const NutritionState& state, double day, double portions,
    const NutritionRules& rules, const SurvivalSample& sample = {});

namespace hunger {
struct Interval {
    NutritionState state;
    double deficitDays;
};
// The reserve can have an earlier clock than the muscle state. Integrate
// only the overlapping deficit when catching it up to the simulation.
Interval advanceInterval(const NutritionState& state, double from, double day,
    const NutritionRules& rules, const SurvivalSample& sample);
double gainScale(const NutritionState& state, NutritionSource source,
    const SurvivalSample& sample, double influence = 1) noexcept;
// Apply a single event at the already advanced clock. The source belongs to
// the current sample, which may differ from the sample covering elapsed time.
void applyMeal(NutritionState& state, double portions, const NutritionRules& rules,
    NutritionSource source, const SurvivalSample& sample);
void applyEnergy(NutritionState& state, double portions, const NutritionRules& rules,
    NutritionSource source);
} // namespace hunger
} // namespace lp
