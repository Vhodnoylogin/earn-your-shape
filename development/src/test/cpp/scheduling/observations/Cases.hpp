#pragma once
#include "living_physique/Deferred.hpp"
#include "living_physique/Observation.hpp"
#include "support/Checks.hpp"
#include <string_view>

#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace lp::test::observations {
inline lp::Observation hit(std::uint32_t actor = 0x14) {
    lp::Observation value;
    value.actor = actor;
    value.target = 0xFF000123;
    value.source = 0x12345;
    value.blocked = true;
    value.power = true;
    return value;
}
inline lp::Observation food() {
    lp::Observation value;
    value.kind = lp::ObservationKind::food;
    value.actor = 0x12345;
    value.source = 0x45678;
    value.day = 123.125;
    return value;
}
inline lp::Observation activity() {
    lp::Observation value;
    value.kind = lp::ObservationKind::activity;
    value.actor = 0x14;
    value.activity = "swim";
    value.units = 31.25;
    value.day = 123.125;
    return value;
}
inline void u32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}
inline std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
    std::uint32_t result = 2166136261u;
    for (auto byte : bytes) result = (result ^ byte) * 16777619u;
    return result;
}
inline std::vector<std::uint8_t> framed(std::string_view json, std::uint32_t schema = 1) {
    std::vector<std::uint8_t> result{'L', 'P', 'I', 'N'};
    u32(result, schema);
    u32(result, static_cast<std::uint32_t>(json.size()));
    result.insert(result.end(), json.begin(), json.end());
    u32(result, checksum(result));
    return result;
}
inline void rejected(const std::vector<std::uint8_t>& bytes) {
    std::vector<lp::Observation> result{food()};
    const auto original = result;
    check(!lp::decodeObservations(bytes, result), "Malformed record accepted");
    check(result == original, "Failed decode changed caller state");
}

void originProvenance();
void frozenFoodSampling();
void capturedFoodRules();
void foodGateAndRefreshOrder();
} // namespace lp::test::observations
