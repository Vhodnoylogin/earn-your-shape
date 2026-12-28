#include "living_physique/Core.hpp"
#include "Validation.hpp"
#include <algorithm>
#include <limits>
#include "Projection.h"

static_assert(morph_matrix::interfaceVersion == 1);
namespace lp {
using detail::require;
namespace {
// Keep the six old inputs and the reserve in their original order. This
// keeps the accumulation order of existing rows independent of opt-in data.
constexpr std::size_t reserveInput = regionCount;
constexpr std::size_t firstMuscle = reserveInput + 1;
constexpr std::size_t inputCount = firstMuscle + muscleCount;
} // namespace
bool sameMorphIdentity(std::string_view left, std::string_view right) noexcept
{
    if (left.size() != right.size()) return false;
    constexpr auto foldAscii = [](char value) {
        return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
    };
    for (std::size_t index = 0; index < left.size(); ++index)
        if (foldAscii(left[index]) != foldAscii(right[index])) return false;
    return true;
}
std::string_view responseName(Response response) noexcept
{
    switch (response) {
    case Response::linear: return "linear";
    case Response::signedSmoothstep: return "signedSmoothstep";
    }
    return "invalid";
}

struct CompiledProjection {
    std::vector<MorphRule> source;
    bool supported{};
    unsigned schemaVersion{};
    Response athleticResponse{}, nutritionResponse{};
    std::vector<morph_matrix::Edge> edges;
    std::vector<morph_matrix::Target> targets;
};
bool valid(const Profile& profile) noexcept
{
    if (profile.id.empty() || profile.id.find('\0') != std::string::npos ||
        (!profile.supported && !profile.morphs.empty()) ||
        (profile.schemaVersion != 1 && profile.schemaVersion != 2) ||
        responseName(profile.athleticResponse) == "invalid" || responseName(profile.nutritionResponse) == "invalid") {
        return false;
    }
    constexpr double floatLimit = static_cast<double>(std::numeric_limits<float>::max());
    for (std::size_t index = 0; index < profile.morphs.size(); ++index) {
        const auto& morph = profile.morphs[index];
        if (morph.name.empty() || morph.name.find('\0') != std::string::npos ||
            !std::isfinite(morph.minimum) || !std::isfinite(morph.maximum) ||
            morph.minimum > 0.0 || morph.maximum < 0.0 ||
            morph.minimum > morph.maximum || morph.minimum < -floatLimit || morph.maximum > floatLimit ||
            !std::isfinite(morph.nutritionBelow) || !std::isfinite(morph.nutritionAbove) ||
            (morph.athleticResponse && responseName(*morph.athleticResponse) == "invalid") ||
            (morph.nutritionResponse && responseName(*morph.nutritionResponse) == "invalid")) {
            return false;
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (sameMorphIdentity(profile.morphs[previous].name, morph.name)) {
                return false;
            }
        }
        for (std::size_t i = 0; i < muscleCount; ++i) {
            if (!std::isfinite(morph.muscleAbove[i]) || !std::isfinite(morph.muscleBelow[i]) ||
                (profile.schemaVersion == 1 && (morph.muscleAbove[i] != 0.0 || morph.muscleBelow[i] != 0.0)))
                return false;
        }
        for (std::size_t i = 0; i < regionCount; ++i) {
            if (!std::isfinite(morph.below[i]) || !std::isfinite(morph.above[i])) {
                return false;
            }
        }
    }
    return true;
}

void compileProfile(Profile& profile)
{
    require(valid(profile), "invalid morph profile");
    auto plan = std::make_shared<CompiledProjection>();
    plan->source = profile.morphs;
    plan->supported = profile.supported;
    plan->schemaVersion = profile.schemaVersion;
    plan->athleticResponse = profile.athleticResponse;
    plan->nutritionResponse = profile.nutritionResponse;
    require(profile.morphs.size() <= std::numeric_limits<std::size_t>::max() / inputCount,
        "morph profile exceeds numerical index range");
    plan->edges.reserve(profile.morphs.size() * inputCount);
    plan->targets.reserve(profile.morphs.size());
    for (std::size_t target = 0; target < profile.morphs.size(); ++target) {
        const auto& morph = profile.morphs[target];
        plan->targets.push_back({morph.minimum, morph.maximum, 1.0});
        const auto count = profile.schemaVersion == 1 ? firstMuscle : inputCount;
        for (std::size_t input = 0; input < count; ++input) {
            const bool nutrition = input == reserveInput;
            const auto response = nutrition ? morph.nutritionResponse.value_or(profile.nutritionResponse)
                                            : morph.athleticResponse.value_or(profile.athleticResponse);
            const double gain = nutrition ? morph.nutritionAbove :
                input < regionCount ? morph.above[input] : morph.muscleAbove[input - firstMuscle];
            const double negativeGain = nutrition ? morph.nutritionBelow :
                input < regionCount ? morph.below[input] : morph.muscleBelow[input - firstMuscle];
            if (profile.schemaVersion == 2 && gain == 0.0 && negativeGain == 0.0) continue;
            plan->edges.push_back({.input = input, .target = target,
                .function = response == Response::linear ? 6U : morph_matrix::signedEndpointSmoothstep,
                .gain = gain, .negativeGain = negativeGain});
        }
    }
    profile.projection = std::move(plan);
}

std::shared_ptr<const CompiledProjection> bindProjection(const Profile& profile)
{
    require(valid(profile), "invalid morph profile");
    auto plan = profile.projection;
    if (!plan || plan->source != profile.morphs || plan->athleticResponse != profile.athleticResponse ||
        plan->nutritionResponse != profile.nutritionResponse || plan->supported != profile.supported ||
        plan->schemaVersion != profile.schemaVersion) {
        Profile bound = profile;
        compileProfile(bound);
        plan = std::move(bound.projection);
    }
    return plan;
}

MorphValues evaluate(const State& state, const Profile& profile, bool includeNutrition)
{
    return evaluate(state, *bindProjection(profile), includeNutrition);
}

MorphValues evaluate(const State& state, const CompiledProjection& projection, bool includeNutrition)
{
    require(valid(state), "invalid simulation state");
    MorphValues values;
    if (!projection.supported) return values;
    // The shared evaluator owns every endpoint product, both layers' single
    // reduction, the one output bound and final binary32 rounding.
    std::array<double, inputCount> inputs{};
    for (std::size_t index = 0; index < regionCount; ++index)
        inputs[index] = state.regions[index].condition;
    if (includeNutrition) inputs[reserveInput] = state.nutrition.reserve;
    for (std::size_t i = 0; i < muscleCount; ++i)
        inputs[firstMuscle + i] = muscleState(state, i).condition;
    std::vector<morph_matrix::Workspace> work(projection.targets.size());
    std::vector<double> outputs(projection.targets.size());
    const morph_matrix::NumericPolicy policy{
        .reduction = morph_matrix::Reduction::scaledCompensated,
        .result = morph_matrix::Precision::binary32};
    const auto status = morph_matrix::evaluate(inputCount, projection.edges.size(),
        projection.targets.size(),
        [&](std::size_t index) noexcept { return inputs[index]; },
        [&](std::size_t index) noexcept {
            auto edge = projection.edges[index];
            if (!includeNutrition && edge.input == reserveInput) edge.gain = edge.negativeGain = 0.0;
            return edge;
        },
        [&](std::size_t index) noexcept {
            return projection.targets[index];
        }, work.data(), policy,
        [&](std::size_t index, double value) noexcept { outputs[index] = value; });
    require(status == morph_matrix::EvaluationStatus::ok, "invalid numerical projection");
    for (std::size_t index = 0; index < projection.source.size(); ++index) {
        values.emplace(projection.source[index].name, static_cast<float>(outputs[index]));
    }
    return values;
}
} // namespace lp
