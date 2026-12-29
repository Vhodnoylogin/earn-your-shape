#pragma once

#include <string_view>

namespace lp {
// Papyrus and RaceMenu compare identifiers without ASCII case distinctions.
// Preserve authored spelling for output, logs and save records.
constexpr bool sameAsciiName(std::string_view left, std::string_view right) noexcept
{
    if (left.size() != right.size()) return false;
    constexpr auto fold = [](char value) {
        return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
    };
    for (std::size_t i = 0; i < left.size(); ++i)
        if (fold(left[i]) != fold(right[i])) return false;
    return true;
}
} // namespace lp
