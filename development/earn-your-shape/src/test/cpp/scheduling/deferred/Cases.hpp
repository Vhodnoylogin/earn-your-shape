#pragma once
#include "config/Config.hpp"
#include "morphs/Projection.hpp"
#include "../Commands.hpp"
#include <nlohmann/json_fwd.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>

namespace lp::test::deferred {
using Json = nlohmann::json;
inline std::shared_ptr<const lp::Profile> profile() {
    return std::make_shared<const lp::Profile>(lp::Profile{"test", "Test", true, {muscle()}});
}

void boundsAndControlReserve();
void movementUnderBackpressure(const lp::Configuration& config);
void earliestDeadlineAndIdle();
void codecAndExtremeValidation();
void foregroundReadyService(const lp::Configuration& config);
void invalidatedReadyDoesNotFillPublicationPass(const lp::Configuration& config);
void admittedPauseSuppressesInFlightPublication();
Json benchmark(const lp::Configuration& config);
} // namespace lp::test::deferred
