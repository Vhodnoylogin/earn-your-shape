#pragma once
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace lp::detail {
inline constexpr double maximumDayExclusive = 9223372036854775808.0; // 2^63
inline bool validDay(double day) noexcept
{
    // The exclusive upper bound makes floor(day) -> int64_t well-defined.
    return std::isfinite(day) && day >= 0.0 && day < maximumDayExclusive;
}

inline bool validName(std::string_view name) noexcept
{
    return !name.empty() && name.find('\0') == std::string_view::npos;
}

inline bool nonnegativeFinite(double value) noexcept
{
    return std::isfinite(value) && value >= 0.0;
}
template <class Message>
inline void require(bool condition, const Message& message)
{
    if (!condition) {
        throw std::invalid_argument(message);
    }
}
} // namespace lp::detail
