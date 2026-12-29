#pragma once

#include "simulation/State.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace lp {
// Stable little-endian format; bounded, finite, atomic decode. No game pointers.
std::vector<std::uint8_t> encode(const State& state);
bool decode(std::span<const std::uint8_t> bytes, State& result) noexcept;
} // namespace lp
