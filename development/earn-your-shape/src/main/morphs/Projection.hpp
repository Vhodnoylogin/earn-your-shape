#pragma once

#include "simulation/State.hpp"
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lp {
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
} // namespace lp
