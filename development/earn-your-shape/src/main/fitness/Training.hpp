#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace lp {
enum class Region : std::size_t { arms, shoulders, chest, core, back, legs, count };
constexpr std::size_t regionCount = static_cast<std::size_t>(Region::count);
using Regions = std::array<double, regionCount>;
inline constexpr std::array<std::string_view, regionCount> regionNames{
    "arms", "shoulders", "chest", "core", "back", "legs"};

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

struct Activity {
    Regions weights{};
    double scale{1.0};
    double energyPerUnit{}; // abstract food portions per admitted activity unit
};

bool valid(const Rules& rules) noexcept;
Regions activityCoefficients(const Activity& activity) noexcept;

namespace fitness {
bool validRegions(const RegionStates& regions, double day) noexcept;
// The simulation validates the clocks and rules before changing a private copy.
// Midnight resets the daily quota independently of the inactivity grace period.
void advanceRegions(RegionStates& regions, double from, double day, bool resetDaily, const Rules& rules);
void applyDeficit(RegionStates& regions, double days, const Rules& rules);
void applyLoad(RegionStates& regions, double day, double units, const Regions& weights,
    const Rules& rules, double gainScale);
} // namespace fitness
} // namespace lp
