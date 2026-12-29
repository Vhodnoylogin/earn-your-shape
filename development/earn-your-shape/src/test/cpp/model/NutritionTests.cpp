#include "model/CoreCases.hpp"

namespace lp::test::core {
void nutritionStandaloneAndDisabled()
{
    lp::NutritionRules rules;
    const lp::NutritionState initial{0, 2};
    auto next = lp::feedNutrition(initial, 50, 1, rules);
    near(next.reserve, 0);
    near(next.day, 50);
    rules.mode = lp::NutritionMode::standalone;
    next = lp::advanceNutrition(initial, 9, rules);
    near(next.reserve, -0.5);
    near(lp::advanceNutrition(initial, 100000, rules).reserve, -1);
    auto split = initial;
    for (unsigned i = 1; i <= 28; ++i) split = lp::advanceNutrition(split, 2 + i * 0.25, rules);
    near(split.reserve, next.reserve);
    auto fed = initial;
    for (unsigned i = 0; i < 100; ++i) fed = lp::feedNutrition(fed, 2, rules.maxMeal, rules);
    near(fed.reserve, 1);
    const auto meal = lp::feedNutrition(initial, 2, 3, rules);
    auto mealSplit = lp::feedNutrition(initial, 2, 1, rules);
    mealSplit = lp::feedNutrition(mealSplit, 2, 2, rules);
    near(meal.reserve, mealSplit.reserve);
    near(lp::advanceNutrition(meal, 3, rules).reserve, 0);
    near(lp::expendNutrition(meal, 2, 3, rules).reserve, initial.reserve);
    near(lp::expendNutrition(meal, 2, std::numeric_limits<double>::max(), rules).reserve, -1);
    rejects([&] { (void)lp::expendNutrition(meal, 2, -1, rules); });
    rules.mode = lp::NutritionMode::off;
    near(lp::advanceNutrition(fed, 1000000, rules).reserve, 1);
    near(lp::expendNutrition(fed, 2, 1000, rules).reserve, 1);
    rejects([&] { (void)lp::advanceNutrition(initial, 1, rules); });
    rejects([&] { (void)lp::feedNutrition(initial, 2, nan, rules); });
    rejects([&] { (void)lp::feedNutrition(initial, 2, 9, rules); });
    rules.reserveDays = 0;
    check(!lp::valid(rules), "zero nutrition timescale accepted");
}

void nutritionSurvivalAndIndependence()
{
    lp::NutritionRules rules;
    rules.mode = lp::NutritionMode::survival;
    const lp::NutritionState initial{0.25, 0};
    check(lp::nutritionSource(rules) == lp::NutritionSource::unavailable, "missing Survival falsely linked");
    near(lp::advanceNutrition(initial, 100, rules).reserve, 0.25);
    near(lp::feedNutrition(initial, 100, 8, rules).reserve, 0.25);
    const lp::SurvivalSample hungry{true, true, 1, 0.08};
    near(lp::advanceNutrition(initial, 7, rules, hungry).reserve, -0.25);
    auto split = lp::advanceNutrition(initial, 3, rules, hungry);
    split = lp::advanceNutrition(split, 7, rules, hungry);
    near(split.reserve, -0.25);
    near(lp::feedNutrition(initial, 0, 3, rules, hungry).reserve, initial.reserve);
    const lp::SurvivalSample threshold{true, true, 0.08, 0.08};
    near(lp::feedNutrition(initial, 0, 3, rules, threshold).reserve, initial.reserve);
    const lp::SurvivalSample fed{true, true, 0, 0.08};
    near(lp::advanceNutrition(initial, 100, rules, fed).reserve, initial.reserve);
    check(lp::feedNutrition(initial, 0, 3, rules, fed).reserve > initial.reserve, "well-fed surplus never credited");
    const auto afterMeal = lp::feedNutrition(initial, 0, 3, rules, fed);
    near(lp::expendNutrition(afterMeal, 0, 3, rules, fed).reserve, initial.reserve);
    near(lp::expendNutrition(initial, 0, 3, rules).reserve, initial.reserve);
    rules.mode = lp::NutritionMode::automatic;
    check(lp::nutritionSource(rules) == lp::NutritionSource::standalone, "auto lacks standalone fallback");
    check(lp::nutritionSource(rules, {false, false, 0, 0.08, false}) == lp::NutritionSource::unavailable,
        "loaded provider with unknown enabled mode silently uses standalone");
    check(lp::nutritionSource(rules, {false, false, 0, 0.08, true}) == lp::NutritionSource::standalone,
        "known disabled or absent provider cannot fall back to standalone");
    check(lp::nutritionSource(rules, hungry) == lp::NutritionSource::survival, "auto misses enabled Survival");
    check(lp::nutritionSource(rules, {false, true, 0}) == lp::NutritionSource::unavailable,
        "broken enabled Survival silently uses standalone");
    auto invalid = hungry; invalid.hunger = nan;
    rejects([&] { (void)lp::advanceNutrition(initial, 7, rules, invalid); });
    auto state = lp::initialState(0);
    state.nutrition.reserve = 0.5;
    auto trained = lp::train(state, 1, 1, allRegions, noDecay());
    near(trained.nutrition.reserve, 0.5);
    trained.nutrition = lp::feedNutrition(trained.nutrition, trained.day, 3, rules, fed);
    const auto expected = lp::train(state, 1, 1, allRegions, noDecay());
    for (std::size_t i = 0; i < lp::regionCount; ++i) near(trained.regions[i].condition, expected.regions[i].condition);
    auto profile = exampleProfile();
    profile.morphs[0].nutritionAbove = 0.7;
    profile.morphs[0].nutritionBelow = -0.6;
    near(lp::evaluate(state, profile).at("Muscle"), 0);
    near(lp::evaluate(state, profile, true).at("Muscle"), 0.35, 1e-6);
    state.nutrition.reserve = -0.5;
    near(lp::evaluate(state, profile, true).at("Muscle"), -0.3, 1e-6);
    profile.morphs[0].nutritionAbove = nan;
    check(!lp::valid(profile), "nonfinite nutrition coefficient accepted");
}
} // namespace lp::test::core
