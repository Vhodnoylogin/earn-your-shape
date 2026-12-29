#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace lp {
enum class Region : std::size_t { arms, shoulders, chest, core, back, legs, count };
constexpr std::size_t regionCount = static_cast<std::size_t>(Region::count);
using Regions = std::array<double, regionCount>;
inline constexpr std::array<std::string_view, regionCount> regionNames{
    "arms", "shoulders", "chest", "core", "back", "legs"};

// Stable six-region API. Optional muscle groups use the gain and decay
// of their parent, but have individual loads and recovery clocks.
inline constexpr std::array<std::string_view, 6> muscleNames{
    "biceps", "triceps", "forearms", "lats", "calves", "glutes"};
inline constexpr std::size_t muscleCount = muscleNames.size();
inline constexpr std::array<Region, muscleCount> muscleParents{
    Region::arms, Region::arms, Region::arms, Region::back, Region::legs, Region::legs};
constexpr std::size_t parentIndex(std::size_t i) noexcept {
    return static_cast<std::size_t>(muscleParents[i]);
}
using MuscleWeights = std::array<double, muscleCount>;

struct Rules {
    Regions gain{0.12, 0.12, 0.12, 0.12, 0.12, 0.12};
    Regions decay{0.035, 0.035, 0.035, 0.035, 0.035, 0.035};
    double graceDays{1.0};
    double dailyLimit{1.0};
};
struct RegionState {
    double condition{}; // [-1, 1], zero is the user's initial appearance
    double lastActiveDay{};
    double dailyLoad{};
};
using RegionStates = std::array<RegionState, regionCount>;

// Kept independent of the calendar and nutrition adapters. Existing saves
// inherit the parent condition, last use and spent quota before the first
// regional load. No extra records are written until that happens.
struct TrainingState {
    RegionStates regions{};
    std::optional<std::array<RegionState, muscleCount>> muscles;
};
inline const RegionState& muscleState(const TrainingState& state, std::size_t i) noexcept {
    return state.muscles ? (*state.muscles)[i] : state.regions[parentIndex(i)];
}
void enableMuscles(TrainingState& state) noexcept;

struct Activity {
    Regions weights{};
    double scale{1.0};
    double energyPerUnit{}; // abstract food portions per admitted activity unit
    std::optional<MuscleWeights> muscles;
};

bool valid(const Rules& rules) noexcept;
Regions activityCoefficients(const Activity& activity) noexcept;

namespace fitness {
bool validRegions(const TrainingState& state, double day) noexcept;
// The simulation validates the clocks and rules before changing a private copy.
// Midnight resets the daily quota independently of the inactivity grace period.
void advanceRegions(TrainingState& state, double from, double day, bool resetDaily, const Rules& rules);
void applyDeficit(TrainingState& state, double days, const Rules& rules);
void applyLoad(TrainingState& state, double day, double units, const Regions& weights,
    const Rules& rules, double gainScale, const std::optional<MuscleWeights>& muscles = {});
} // namespace fitness
} // namespace lp
