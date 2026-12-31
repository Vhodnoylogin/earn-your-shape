#pragma once
#include "simulation/State.hpp"
#include <optional>
#include <cmath>

namespace lp {
// Session-local, one player only. Never interpolate across a wait or a load.
struct ConditionHistory {
    struct Point { double day{-1}; Regions values{}; double reserve{}; };
    std::array<Point, 98> samples{};
    std::optional<double> since;
    std::array<std::optional<double>, regionCount> trained{};
    void observe(const State& state) noexcept {
        if (!since) since = state.day;
        auto& point = samples[static_cast<std::size_t>(std::fmod(std::floor(state.day * 96), 98.0))];
        point.day = state.day;
        point.reserve = state.nutrition.reserve;
        for (std::size_t i = 0; i < regionCount; ++i) point.values[i] = state.regions[i].condition;
    }
    const Point* previous(double day) const noexcept {
        if (!since || day - *since < 1) return nullptr;
        const Point* best{};
        for (const auto& point : samples)
            if (point.day >= 0 && std::abs(day - 1 - point.day) <= 1.0 / 96 &&
                (!best || std::abs(day - 1 - point.day) < std::abs(day - 1 - best->day))) best = &point;
        return best;
    }
    void exercise(double day, double units, const Activity& activity) noexcept {
        if (units <= 0 || activity.scale <= 0) return;
        for (std::size_t i = 0; i < regionCount; ++i)
            if (activity.weights[i] > 0) trained[i] = day;
    }
};
struct ConditionReport {
    State state;
    ConditionHistory history;
    bool active;
    SurvivalSample sample;
};
}
