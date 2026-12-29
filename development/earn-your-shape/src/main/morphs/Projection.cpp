#include "morphs/Projection.hpp"
#include "common/Validation.hpp"
#include <array>
#include <limits>
#include "Projection.h"

static_assert(morph_matrix::interfaceVersion == 1);
namespace lp {
using detail::require;
struct CompiledProjection {
    std::vector<MorphRule> source;
    bool supported{};
    unsigned schemaVersion{};
    Response athleticResponse{}, nutritionResponse{};
    std::vector<morph_matrix::Edge> edges;
    std::vector<morph_matrix::Target> targets;
};

namespace {
// Keep the six old inputs and the reserve in their original order. This
// keeps the accumulation order of existing rows independent of opt-in data.
constexpr std::size_t reserveInput = regionCount;
constexpr std::size_t firstMuscle = reserveInput + 1;
constexpr std::size_t inputCount = firstMuscle + muscleCount;

std::shared_ptr<const CompiledProjection> buildProjection(const Profile& profile)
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
    return plan;
}
} // namespace

void compileProfile(Profile& profile)
{
    profile.projection = buildProjection(profile);
}

std::shared_ptr<const CompiledProjection> bindProjection(const Profile& profile)
{
    // The plan holds a validated, immutable snapshot. Check every field that
    // affects its meaning before reusing it. Only the id is validated separately.
    const auto& plan = profile.projection;
    if (plan && detail::validName(profile.id) && plan->supported == profile.supported &&
        plan->schemaVersion == profile.schemaVersion && plan->athleticResponse == profile.athleticResponse &&
        plan->nutritionResponse == profile.nutritionResponse && plan->source == profile.morphs)
        return plan;
    return buildProjection(profile);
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
    // Stock profiles fit on the caller's stack. Larger custom profiles keep
    // the same evaluator and per-call ownership without a large fixed frame.
    constexpr std::size_t localCount = 32;
    std::array<morph_matrix::Workspace, localCount> localWork;
    std::array<double, localCount> localOutputs;
    const auto size = projection.targets.size();
    std::vector<morph_matrix::Workspace> extraWork(size > localCount ? size : 0);
    std::vector<double> extraOutputs(extraWork.size());
    auto* work = size > localCount ? extraWork.data() : localWork.data();
    auto* outputs = size > localCount ? extraOutputs.data() : localOutputs.data();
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
        }, work, policy,
        [&](std::size_t index, double value) noexcept { outputs[index] = value; });
    require(status == morph_matrix::EvaluationStatus::ok, "invalid numerical projection");
    for (std::size_t index = 0; index < projection.source.size(); ++index) {
        values.emplace(projection.source[index].name, static_cast<float>(outputs[index]));
    }
    return values;
}
} // namespace lp
