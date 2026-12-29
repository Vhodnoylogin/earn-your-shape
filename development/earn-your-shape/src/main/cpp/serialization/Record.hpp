#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace lp::record {
inline void append32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

inline void append64(std::vector<std::uint8_t>& bytes, std::uint64_t value)
{
    for (unsigned shift = 0; shift < 64; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

inline std::uint32_t read32(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept
{
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        value |= static_cast<std::uint32_t>(bytes[offset++]) << shift;
    }
    return value;
}

inline std::uint64_t read64(std::span<const std::uint8_t> bytes, std::size_t offset) noexcept
{
    std::uint64_t value = 0;
    for (unsigned shift = 0; shift < 64; shift += 8) {
        value |= static_cast<std::uint64_t>(bytes[offset++]) << shift;
    }
    return value;
}

inline std::uint32_t checksum(std::span<const std::uint8_t> bytes) noexcept
{
    // FNV-1a detects accidental corruption; it is not an authentication code.
    std::uint32_t hash = 2166136261u;
    for (const auto byte : bytes) {
        hash = (hash ^ byte) * 16777619u;
    }
    return hash;
}
// The three co-save payloads have different schemas but share this envelope.
inline constexpr std::size_t overhead = 16;
inline bool matches(std::span<const std::uint8_t> bytes, std::string_view tag, std::size_t limit) noexcept
{
    return tag.size() == 4 && bytes.size() >= overhead && bytes.size() <= limit &&
        std::equal(tag.begin(), tag.end(), bytes.begin()) &&
        read32(bytes, 8) == bytes.size() - overhead &&
        read32(bytes, bytes.size() - 4) == checksum(bytes.first(bytes.size() - 4));
}

inline std::vector<std::uint8_t> wrap(std::string_view tag, std::uint32_t version,
    std::string_view payload, std::size_t limit)
{
    if (tag.size() != 4 || limit < overhead || payload.size() > limit - overhead || payload.size() > UINT32_MAX)
        throw std::invalid_argument("Invalid co-save tag or payload size");
    std::vector<std::uint8_t> bytes;
    bytes.reserve(payload.size() + overhead);
    bytes.insert(bytes.end(), tag.begin(), tag.end());
    append32(bytes, version);
    append32(bytes, static_cast<std::uint32_t>(payload.size()));
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    append32(bytes, checksum(bytes));
    return bytes;
}
} // namespace lp::record
