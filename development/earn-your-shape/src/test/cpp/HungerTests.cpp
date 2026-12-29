#include "hunger/Nutrition.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
using namespace lp;
constexpr NutritionRules rules{NutritionMode::standalone};
constexpr SurvivalSample fed{true, true, 0};
constexpr SurvivalSample hungry{true, true, 1};

void near(double actual, double expected)
{
    if (!std::isfinite(actual) || std::abs(expected - actual) > 2e-12)
        throw std::runtime_error("nutrition result outside tolerance");
}

void intervals()
{
    // Nutrition starts before the simulation. Only the time following day 4
    // may reduce muscle condition. After 14 days all demand is unbuffered.
    const auto start = NutritionState{0, 0};
    const auto whole = hunger::advanceInterval(start, 4, 24, rules, {});
    const auto prefix = hunger::advanceInterval(start, 4, 5.75, rules, {});
    const auto tail = hunger::advanceInterval(prefix.state, 5.75, 24, rules, {});
    const auto caughtUp = hunger::advanceInterval(advanceNutrition(start, 4, rules), 4, 24, rules, {});
    near(whole.state.reserve, -1);
    near(whole.deficitDays, prefix.deficitDays + tail.deficitDays);
    near(whole.deficitDays, caughtUp.deficitDays);
    near(hunger::advanceInterval(whole.state, 24, 25, rules, {}).deficitDays, 1);
    near(hunger::gainScale(whole.state, NutritionSource::standalone, {}), 0);
    near(hunger::gainScale(whole.state, NutritionSource::off, {}), 1);
    near(hunger::gainScale(whole.state, NutritionSource::survival, fed), 1);
    near(hunger::gainScale(whole.state, NutritionSource::survival, hungry), 0);
    try {
        (void)hunger::advanceInterval(whole.state, 23, 25, rules, {});
        throw std::runtime_error("inverted clocks accepted");
    } catch (const std::invalid_argument&) {}
}

void eventAfterInterval()
{
    constexpr NutritionRules official{NutritionMode::survival};
    auto step = hunger::advanceInterval({}, 0, 7, official, hungry);
    near(step.state.reserve, -0.5);
    const auto source = nutritionSource(official, fed);
    hunger::applyMeal(step.state, 3, official, source, fed);
    near(step.state.reserve, -0.5 + 1.0 / 14);
    near(step.state.day, 7);
    auto boundary = fed;
    boundary.hunger = fed.wellFedThreshold;
    hunger::applyMeal(step.state, 3, official, source, boundary);
    near(step.state.reserve, -0.5 + 1.0 / 14);
    hunger::applyEnergy(step.state, std::numeric_limits<double>::max(), official, source);
    near(step.state.reserve, -1);
    const auto paused = hunger::advanceInterval({0.5, 7}, 7, 100, official, {});
    near(paused.state.reserve, 0.5);
    near(paused.state.day, 100);
    near(paused.deficitDays, 0);
}
} // namespace

int main()
{
    intervals();
    eventAfterInterval();
}
