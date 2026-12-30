#pragma once
#include "morphs/Projection.hpp"
#include "serialization/State.hpp"
#include "Sequential.hpp"
#include "support/Checks.hpp"
#include <chrono>
#include <thread>

namespace lp::test {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

inline void same(const State& actual, const State& expected)
{
    check(encode(actual) == encode(expected), "state differs from sequential core (bit exact)");
}

inline DeferredCommand command(double day, CommandKind kind = CommandKind::activity)
{
    DeferredCommand result;
    result.kind = kind;
    result.day = day;
    result.units = kind == CommandKind::food ? 2.0 : 0.6;
    result.activity.weights = {1, .8, .7, .6, .9, 1};
    result.activity.scale = .7;
    result.activity.energyPerUnit = .04;
    result.nutrition.mode = NutritionMode::standalone;
    return result;
}

inline MorphRule muscle()
{
    MorphRule morph;
    morph.name = "Muscle";
    morph.above = {1, .2, .3, .1, .2, .5};
    morph.below = {-1, -.1, -.2, -.3, -.4, -.5};
    morph.nutritionAbove = -.3;
    return morph;
}

template<class Predicate>
void eventually(Predicate predicate)
{
    const auto deadline = Clock::now() + 5s;
    while (!predicate()) {
        check(Clock::now() < deadline, "worker deadline exceeded");
        std::this_thread::sleep_for(1ms);
    }
}
} // namespace lp::test
