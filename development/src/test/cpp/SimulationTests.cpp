#include "living_physique/Simulation.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace lp;
constexpr NutritionRules standalone{NutritionMode::standalone};
constexpr NutritionRules survival{NutritionMode::survival};
constexpr SurvivalSample hungry{true, true, 1};
constexpr SurvivalSample fed{true, true, 0};
constexpr Exercise arms{Activity{{1, 0, 0, 0, 0, 0}, 1, 0.5}, 1};

void check(bool ok, const char* reason)
{
    if (!ok) throw std::runtime_error(reason);
}
void near(double left, double right)
{
    if (!std::isfinite(left) || std::abs(left - right) > 2e-12)
        throw std::runtime_error("simulation differs from expected value");
}

void unchangedTraining()
{
    auto state = initialState(1.0);
    state.nutrition.reserve = -1;
    StepEffects effects;
    const auto trained = simulate(state, 3, {}, {}, hungry, fed, arms, &effects);
    auto expected = trainActivity(state, 3, arms.units, arms.activity, {});
    expected.nutrition.day = 3;
    check(encode(trained) == encode(expected), "muscles only must ignore a stored deficit");
    near(effects.deficitDays, 0);
    near(effects.energyPortions, 0);
    const auto afterMeal = simulate(trained, 3, {}, {}, {}, {}, Meal{5});
    check(encode(trained) == encode(afterMeal), "meal changed muscle-only state");
    check(simulate(trained, 8, {}, {}, {}, {}).regions[0].condition < trained.regions[0].condition,
        "inactivity did not cost muscle");
}

void integratedLoss()
{
    auto state = initialState(0);
    state.regions[0].condition = 0.75;
    Rules rules;
    rules.graceDays = 100;
    StepEffects effects;
    const auto end = simulate(state, 21, rules, standalone, {}, {}, {}, &effects);
    // Day 2.1 to day 14 forms a triangle. The following week is fully depleted.
    constexpr double days = (14 - 2.1) / 2 + 7;
    near(effects.deficitDays, days);
    near(end.regions[0].condition, -1 + 1.75 * std::exp(-2 * 0.035 * days));
    near(end.nutrition.reserve, -1);
    auto split = state;
    for (unsigned step = 1; step <= 21 * 24; ++step)
        split = simulate(split, step / 24.0, rules, standalone, {}, {});
    near(split.regions[0].condition, end.regions[0].condition);
    near(split.nutrition.reserve, end.nutrition.reserve);
    auto empty = simulate(end, 21, rules, standalone, {}, {}, arms);
    near(empty.regions[0].dailyLoad, 1);
    near(empty.regions[0].condition, end.regions[0].condition);
    empty = simulate(empty, 21, rules, standalone, {}, {}, Meal{8});
    near(empty.regions[0].condition, end.regions[0].condition);
    near(empty.nutrition.reserve, -1 + 8.0 / 42);
    state.nutrition.reserve = -0.575;
    const auto half = simulate(state, 0, rules, standalone, {}, {}, arms);
    near(half.regions[0].condition, 1 - 0.25 * std::exp(-0.06));
}

void portions()
{
    auto balanced = initialState(0);
    auto excess = balanced;
    auto deficit = balanced;
    for (int day = 0; day < 28; ++day) {
        for (auto* state : {&balanced, &excess, &deficit})
            *state = simulate(*state, day, {}, standalone, {}, {}, arms);
        balanced = simulate(balanced, day + 1, {}, standalone, {}, {}, Meal{3.5});
        excess = simulate(excess, day + 1, {}, standalone, {}, {}, Meal{6});
        deficit = simulate(deficit, day + 1, {}, standalone, {}, {}, Meal{1});
    }
    near(balanced.nutrition.reserve, 0);
    near(excess.nutrition.reserve, 1);
    near(deficit.nutrition.reserve, -1 + 1.0 / 42);
    near(excess.regions[0].condition, balanced.regions[0].condition);
    near(balanced.regions[0].condition, 1 - std::exp(-28 * .12));
    check(deficit.regions[0].condition < 0, "regular exercise bypasses sustained underfeeding");
}

void authority()
{
    auto state = initialState(0);
    state.nutrition.reserve = -0.5;
    Rules rules;
    rules.graceDays = 100;
    const auto full = simulate(state, 30, rules, survival, fed, hungry, Meal{2});
    near(full.nutrition.reserve, -0.5);
    near(full.regions[0].condition, 0);
    const auto empty = simulate(state, 14, rules, survival, hungry, fed, Meal{2});
    near(empty.nutrition.reserve, -1 + 2.0 / 42);
    check(empty.regions[0].condition < 0, "current sample erased past hunger");
    const auto disabled = simulate(state, 30, rules, survival, {}, {}, arms);
    near(disabled.nutrition.reserve, -0.5);
    near(disabled.regions[0].condition, 1.0 - std::exp(-0.12));
    near(simulate(disabled, 31, rules, survival, hungry, hungry).nutrition.reserve, -0.5 - 1.0 / 14);
    const SurvivalSample half{true, true, .54, .08};
    const auto partial = simulate(state, 14, rules, survival, half, half);
    const auto exact = simulate(state, 7, rules, standalone, {}, {});
    near(partial.nutrition.reserve, exact.nutrition.reserve);
    near(partial.regions[0].condition, exact.regions[0].condition);
}
// Compare the fused simulation path to the public, independently stepped
// reserve API across source transitions, including a lagging nutrition clock.
void intervalAndActionSources()
{
    constexpr SurvivalSample samples[]{
        {}, hungry, fed, {true, true, .08}, {false, true, 0}, {false, false, 0, .08, false}
    };
    for (const auto mode : {NutritionMode::off, NutritionMode::standalone,
                            NutritionMode::survival, NutritionMode::automatic}) {
        const NutritionRules rules{mode};
        for (const auto& previous : samples) for (const auto& current : samples) {
            auto state = initialState(4);
            state.nutrition = {-.1, 1};
            const auto elapsed = advanceNutrition(state.nutrition, 7, rules, previous);
            StepEffects effects;
            const auto meal = simulate(state, 7, {}, rules, previous, current, Meal{2}, &effects);
            const auto expectedMeal = feedNutrition(elapsed, 7, 2, rules, current);
            check(effects.beforeAction.nutrition.reserve == elapsed.reserve &&
                  meal.nutrition.reserve == expectedMeal.reserve && meal.nutrition.day == 7,
                  "Meal used the current sample for elapsed time or the past sample for credit");
            const auto exercise = simulate(state, 7, {}, rules, previous, current, arms, &effects);
            const auto expectedExercise = expendNutrition(elapsed, 7, .5, rules, current);
            check(effects.beforeAction.nutrition.reserve == elapsed.reserve &&
                  exercise.nutrition.reserve == expectedExercise.reserve && exercise.nutrition.day == 7,
                  "Exercise charged reserve twice or used the wrong sample");
            near(effects.energyPortions, nutritionActive(nutritionSource(rules, current)) ? .5 : 0);
        }
    }
}
} // namespace

int main()
{
    try {
        unchangedTraining();
        integratedLoss();
        portions();
        authority();
        intervalAndActionSources();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
