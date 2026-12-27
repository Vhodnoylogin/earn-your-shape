#pragma once
#include "living_physique/Deferred.hpp"
#include "living_physique/Simulation.hpp"

namespace lp::test {
// Synchronous model for scheduling tests. No queue, checkpoint, thread or
// retry state is shared with the interpreter under test. SimulationTests
// separately checks the arithmetic against closed-form expectations.
inline void reference(State& state, std::optional<SurvivalSample>& held, const DeferredCommand& c)
{
    Action event;
    switch (c.kind) {
    case CommandKind::activity: event = Exercise{c.activity, c.units}; break;
    case CommandKind::food: event = Meal{c.units}; break;
    default: break;
    }
    state = simulate(state, c.day, c.rules, c.nutrition, held.value_or(c.sample), c.sample, event);
    held = c.sample;
}
} // namespace lp::test
