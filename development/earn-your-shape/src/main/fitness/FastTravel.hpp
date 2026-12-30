#pragma once

#include "fitness/Training.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace lp {
inline constexpr std::array<std::uint8_t, 4> travelRates{0, 25, 50, 100};
inline constexpr std::uint8_t defaultTravelRate = 25;

constexpr std::optional<std::uint8_t> travelRate(std::int64_t percent) noexcept {
    for (auto rate : travelRates) if (percent == rate) return rate;
    return {};
}

// The walking activity comes from the installed matrix. A mounted or
// uncertain departure never submits walking, even after an automatic dismount.
struct TravelPolicy {
    std::uint8_t inactivityPercent{defaultTravelRate};
    bool onFoot{};
    bool operator==(const TravelPolicy&) const = default;
};

struct FastTravel {
    double days{};
    TravelPolicy policy;
    Activity walk;

    // Game hours are not observed real seconds. At the default walk weights
    // one hour uses 0.5% of the leg quota. Cap one trip at six minutes of
    // equivalent walking, even when a travel mod advances several days.
    double walkingSeconds() const noexcept {
        return policy.onFoot ? std::min(days * 240.0, 360.0) : 0.0;
    }
};
} // namespace lp
