#pragma once

#include "simulation/State.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace lp {
// Stable little-endian format; bounded, finite, atomic decode. No game pointers.
inline constexpr std::size_t legacyStateBytes = 32 + regionCount * 24;
inline constexpr std::size_t baseStateBytes = legacyStateBytes + 16;
inline constexpr std::size_t regionalStateBytes = baseStateBytes + muscleCount * 24;
std::vector<std::uint8_t> encode(const State& state);
bool decode(std::span<const std::uint8_t> bytes, State& result) noexcept;
} // namespace lp
