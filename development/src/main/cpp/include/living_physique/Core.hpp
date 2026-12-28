#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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
struct State {
    double day{};
    std::int64_t quotaDay{};
    std::array<RegionState, regionCount> regions{};
    NutritionState nutrition{};
    // Missing in old checkpoints. Until the first regional exercise the
    // implicit condition, clock and amount already spent equal the parent's.
    std::optional<std::array<RegionState, muscleCount>> muscles;
};
inline const RegionState& muscleState(const State& state, std::size_t i) noexcept {
    return state.muscles ? (*state.muscles)[i] : state.regions[parentIndex(i)];
}
void enableMuscles(State& state) noexcept;

// Pure functions: reject invalid inputs without partially mutating state.
bool valid(const Rules& rules) noexcept;
bool valid(const State& state) noexcept;
State initialState(double day);
State advance(const State& state, double day, const Rules& rules);
State train(const State& state, double day, double units,
            const Regions& weights, const Rules& rules);

enum class Response : std::uint8_t { linear, signedSmoothstep };
std::string_view responseName(Response response) noexcept;
bool sameMorphIdentity(std::string_view left, std::string_view right) noexcept;
struct MorphRule {
    // Preserve authored spelling; one profile must have distinct ASCII-casefold
    // output identities because SKEE treats those names as the same control.
    std::string name;
    Regions below{}; // morph contribution at condition -1, scaled by abs(condition)
    Regions above{}; // morph contribution at condition +1
    double minimum{-1.0};
    double maximum{1.0};
    double nutritionBelow{};
    double nutritionAbove{};
    std::optional<Response> athleticResponse;
    std::optional<Response> nutritionResponse;
    MuscleWeights muscleBelow{}, muscleAbove{};
    bool operator==(const MorphRule&) const = default;
};
struct CompiledProjection;
struct Profile {
    std::string id;
    std::string description;
    bool supported{true};
    std::vector<MorphRule> morphs;
    unsigned schemaVersion{1};
    Response athleticResponse{Response::linear};
    Response nutritionResponse{Response::linear};
    std::shared_ptr<const CompiledProjection> projection;
};
using MorphValues = std::map<std::string, float, std::less<>>;
bool valid(const Profile& profile) noexcept;
// Configuration adapters compile once before publishing their immutable profile.
// Manually constructed/edited profiles use the same binder and evaluator.
void compileProfile(Profile& profile);
std::shared_ptr<const CompiledProjection> bindProjection(const Profile& profile);
MorphValues evaluate(const State& state, const Profile& profile, bool includeNutrition = false);
MorphValues evaluate(const State& state, const CompiledProjection& projection, bool includeNutrition = false);

// Stable little-endian format; bounded, finite, atomic decode. No game pointers.
inline constexpr std::size_t legacyStateBytes = 32 + regionCount * 24;
inline constexpr std::size_t baseStateBytes = legacyStateBytes + 16;
inline constexpr std::size_t regionalStateBytes = baseStateBytes + muscleCount * 24;
std::vector<std::uint8_t> encode(const State& state);
bool decode(std::span<const std::uint8_t> bytes, State& result) noexcept;
} // namespace lp
