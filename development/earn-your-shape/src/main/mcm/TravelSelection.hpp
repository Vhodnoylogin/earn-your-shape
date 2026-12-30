#pragma once

#include "fitness/FastTravel.hpp"
#include <span>

namespace lp {
inline constexpr std::uint32_t travelRecordId = 0x5446504C; // LPFT
inline constexpr std::uint32_t travelRecordVersion = 1;

// Persist the percentage rather than a UI row. Missing records inherit JSON.
inline bool readTravelSelection(std::optional<std::uint8_t>& choice, std::uint32_t version,
                                std::span<const std::uint8_t> bytes) noexcept {
    if (choice || version != travelRecordVersion || bytes.size() != 1) return false;
    choice = travelRate(bytes.front());
    return choice.has_value();
}
} // namespace lp
