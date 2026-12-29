#include "model/CoreCases.hpp"
#include "adapters/racemenu/MorphWrite.hpp"

namespace lp::test::core {
void morphSignsSumsClampsAndZeros()
{
    auto profile = exampleProfile();
    auto state = lp::initialState(0);
    state.regions[0].condition = -0.5;
    state.regions[1].condition = 0.5;
    auto values = lp::evaluate(state, profile);
    near(values.at("Muscle"), -0.6, 1e-6);
    state.regions[0].condition = 0.5;
    state.regions[1].condition = -0.5;
    near(lp::evaluate(state, profile).at("Muscle"), 0.6, 1e-6);
    profile.morphs[0].minimum = -0.25;
    profile.morphs[0].maximum = 0.25;
    near(lp::evaluate(state, profile).at("Muscle"), 0.25);
    state.regions[0].condition = -0.5;
    state.regions[1].condition = 0.5;
    near(lp::evaluate(state, profile).at("Muscle"), -0.25);
    values = lp::evaluate(lp::initialState(0), profile);
    check(values.size() == 1 && values.contains("Muscle"), "zero morph was omitted");
    near(values.at("Muscle"), 0);
    profile.morphs[0].minimum = 0;
    profile.morphs[0].maximum = 0;
    near(lp::evaluate(state, profile).at("Muscle"), 0);
}

void profileValidationAndUnsupported()
{
    const auto baseline = exampleProfile();
    check(lp::valid(baseline), "example profile invalid");
    auto profile = baseline;
    profile.id.clear();
    check(!lp::valid(profile), "empty profile id accepted");
    profile = baseline;
    profile.id = std::string("Foo\0Bar", 7);
    check(!lp::valid(profile), "embedded NUL profile id accepted");
    profile = baseline;
    profile.morphs[0].name.clear();
    check(!lp::valid(profile), "empty morph name accepted");
    profile = baseline;
    profile.morphs[0].name = std::string("Foo\0Bar", 7);
    check(!lp::valid(profile), "embedded NUL morph name accepted");
    profile = baseline;
    profile.morphs.push_back(profile.morphs[0]);
    check(!lp::valid(profile), "duplicate morph names accepted");
    profile = baseline;
    profile.morphs[0].minimum = 2;
    check(!lp::valid(profile), "reversed limits accepted");
    profile = baseline;
    profile.morphs[0].minimum = 0.125;
    check(!lp::valid(profile), "positive-only clamp changed initial appearance");
    rejects([&] { (void)lp::evaluate(lp::initialState(0), profile); });
    profile = baseline;
    profile.morphs[0].maximum = -0.125;
    check(!lp::valid(profile), "negative-only clamp changed initial appearance");
    rejects([&] { (void)lp::evaluate(lp::initialState(0), profile); });
    for (const double invalid : {nan, infinity, -infinity}) {
        profile = baseline;
        profile.morphs[0].below[4] = invalid;
        check(!lp::valid(profile), "nonfinite below coefficient accepted");
        profile = baseline;
        profile.morphs[0].above[2] = invalid;
        check(!lp::valid(profile), "nonfinite above coefficient accepted");
        profile = baseline;
        profile.morphs[0].maximum = invalid;
        check(!lp::valid(profile), "nonfinite morph bound accepted");
    }
    profile = baseline;
    profile.morphs[0].maximum = std::numeric_limits<double>::max();
    check(!lp::valid(profile), "unrepresentable float limit accepted");
    rejects([&] { (void)lp::evaluate(lp::initialState(0), profile); });
    profile = baseline;
    profile.supported = false;
    check(!lp::valid(profile), "unsupported profile retained morphs");
    rejects([&] { (void)lp::evaluate(lp::initialState(0), profile); });
    profile.morphs.clear();
    check(lp::valid(profile), "empty unsupported profile invalid");
    check(lp::evaluate(lp::initialState(0), profile).empty(), "unsupported profile produced morphs");
    auto badState = lp::initialState(0);
    badState.regions[0].condition = nan;
    rejects([&] { (void)lp::evaluate(badState, baseline); });
}

void morphExtremeFiniteCoefficients()
{
    auto profile = exampleProfile();
    const double huge = std::numeric_limits<double>::max();
    profile.morphs[0].above = {huge, huge, 0, 0, 0, 0};
    auto state = lp::initialState(0);
    for (auto& region : state.regions) {
        region.condition = 1;
    }
    check(lp::valid(profile), "finite extreme coefficients rejected");
    near(lp::evaluate(state, profile).at("Muscle"), 1);
    profile.morphs[0].above = {-huge, -huge, 0, 0, 0, 0};
    near(lp::evaluate(state, profile).at("Muscle"), -1);
    profile.morphs[0].above = {huge, -huge, 0.25, 0, 0, 0};
    near(lp::evaluate(state, profile).at("Muscle"), 0.25);
}

void morphProviderIdentityValidation()
{
    for (const auto* alias : {"muscle", "MUSCLE"}) {
        for (const bool zero : {false, true}) {
            auto profile = exampleProfile();
            auto duplicate = profile.morphs.front();
            duplicate.name = alias;
            if (zero) {
                duplicate.below.fill(0.0); duplicate.above.fill(0.0);
                duplicate.nutritionBelow = duplicate.nutritionAbove = 0.0;
            }
            profile.morphs.push_back(duplicate);
            check(!lp::valid(profile), "case-only output aliases accepted");
            rejects([&] { (void)lp::evaluate(lp::initialState(0), profile); });
        }
    }
    auto profile = exampleProfile();
    auto distinct = profile.morphs.front();
    distinct.name = "mUsClE2";
    profile.morphs.push_back(distinct);
    check(lp::valid(profile), "distinct provider output name rejected");
    auto state = lp::initialState(0);
    state.regions[0].condition = .5;
    const auto values = lp::evaluate(state, profile);
    check(values.size() == 2 && values.contains("Muscle") && values.contains("mUsClE2") &&
        !values.contains("muscle2"), "valid authored output spelling changed");
    near(values.at("Muscle"), values.at("mUsClE2"));
}

void sharedProjectionBindingRegression()
{
    const double huge = std::numeric_limits<double>::max();
    lp::MorphRule cancellation;
    cancellation.name = "ZCancellation";
    cancellation.above = {huge, -huge, 0, 0, 0, 0};
    cancellation.below = cancellation.above;
    cancellation.nutritionAbove = 0.5;
    cancellation.nutritionBelow = -0.5;
    lp::MorphRule signedRange;
    signedRange.name = "ASignedRange";
    signedRange.above = {-2, 0.4, 0, 0, 0, 0};
    signedRange.below = {2, 0.4, 0, 0, 0, 0};
    signedRange.minimum = -0.375;
    signedRange.maximum = 0.625;
    lp::MorphRule tiny;
    tiny.name = "MTinyGain";
    tiny.above[0] = 1e-7;
    tiny.below[0] = -2e-7;
    lp::MorphRule zero;
    zero.name = "Zero";
    zero.above.fill(-0.0);
    zero.below.fill(-0.0);
    zero.nutritionAbove = -0.0;
    zero.nutritionBelow = -0.0;
    const lp::Profile profile{"binding", "Numerical binding regression", true,
        {cancellation, signedRange, tiny, zero}};
    auto state = lp::initialState(0);
    state.regions[0].condition = 1;
    state.regions[1].condition = 1;
    state.nutrition.reserve = 0.5;
    const auto withoutNutrition = lp::evaluate(state, profile);
    const auto withNutrition = lp::evaluate(state, profile, true);
    check(withNutrition.size() == 4, "named outputs were omitted or duplicated");
    check(withoutNutrition.at("ZCancellation") == 0.0F &&
        withNutrition.at("ZCancellation") == 0.25F,
        "optional seventh term changed large-coefficient cancellation");
    check(withNutrition.at("ASignedRange") == -0.375F,
        "target order or signed lower bound changed");
    check(withNutrition.at("MTinyGain") == static_cast<float>(1e-7),
        "binary64 coefficients were pruned or rounded before evaluation");
    check(withNutrition.at("Zero") == 0.0F && !std::signbit(withNutrition.at("Zero")),
        "explicit neutral output changed");
    check(lp::morphWrite(0.001F, withNutrition.at("Zero"), 0.002, false) == lp::MorphWrite::clear,
        "numerical zero no longer clears a previous owned contribution");

    state.regions[0].condition = -1;
    state.regions[1].condition = -1;
    state.nutrition.reserve = -0.5;
    const auto negative = lp::evaluate(state, profile, true);
    check(negative.at("ZCancellation") == -0.25F &&
        negative.at("ASignedRange") == 0.625F &&
        negative.at("MTinyGain") == static_cast<float>(-2e-7),
        "negative endpoint bindings or signed upper bound changed");
    check(lp::evaluate(state, {"empty", "Empty checked profile", true, {}}).empty(),
        "empty checked matrix produced output");
}

void exactMorphRemovalIgnoresUpdateThreshold()
{
    constexpr double epsilon = 0.002;
    float owned = 0.0F;
    bool hasOwned = false;
    const auto apply = [&](float value) {
        switch (lp::morphWrite(owned, value, epsilon, false)) {
        case lp::MorphWrite::keep: break;
        case lp::MorphWrite::set: owned = value; hasOwned = true; break;
        case lp::MorphWrite::clear: owned = 0.0F; hasOwned = false; break;
        }
    };
    apply(0.0035F);
    check(hasOwned && owned == 0.0035F, "initial owned contribution was suppressed");
    apply(0.001F);
    check(hasOwned && owned == 0.001F, "small nonzero contribution was not reached");
    apply(0.0F);
    check(!hasOwned && owned == 0.0F, "sub-threshold contribution survived exact removal");
    check(lp::morphWrite(0.001F, 0.0015F, epsilon, false) == lp::MorphWrite::keep,
        "ordinary nonzero epsilon suppression changed");
    check(lp::morphWrite(0.001F, 0.0015F, epsilon, true) == lp::MorphWrite::set,
        "reset must restore even a small nonzero contribution");
    check(lp::morphWrite(-0.001F, -0.0F, epsilon, false) == lp::MorphWrite::clear,
        "negative contribution survived exact removal");
    check(lp::morphWrite(0.0F, 0.0F, epsilon, false) == lp::MorphWrite::keep,
        "already absent contribution triggered a redundant update");
    check(lp::morphWrite(0.1F, std::numeric_limits<float>::quiet_NaN(), epsilon, false) == lp::MorphWrite::keep,
        "nonfinite desired contribution was written");
    check(lp::morphWrite(std::numeric_limits<float>::quiet_NaN(), 0.0F, epsilon, false) == lp::MorphWrite::clear,
        "nonfinite previous contribution survived removal");
}
} // namespace lp::test::core
