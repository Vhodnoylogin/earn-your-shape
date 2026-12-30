#pragma once
#include "fitness/ConditionHistory.hpp"
#include <algorithm>
#include <format>
#include <vector>

namespace lp {
inline std::vector<std::string> describeCondition(const ConditionReport& report,
                                                 const Rules& rules, const NutritionRules& nutrition) {
    if (!report.active) return {"Paused"};
    const auto& s = report.state;
    const auto source = nutritionSource(nutrition, report.sample);
    const auto scale = hunger::gainScale(s.nutrition, source, report.sample, nutrition.influence);
    const auto* old = report.history.previous(s.day);
    auto delta = [&](double value) { return old ? std::format("{:+.1f}", value * 100) : "--"; };
    std::vector<std::string> rows{
        std::string(nutritionSourceName(source)),
        std::format("{:+.1f} / {}", s.nutrition.reserve * 100,
            delta(s.nutrition.reserve - (old ? old->reserve : 0))),
        std::format("{:.0f}%", scale * 100)};
    for (std::size_t i = 0; i < regionCount; ++i) {
        const auto& r = s.regions[i];
        const auto last = report.history.trained[i];
        const auto grace = std::max(0.0, r.lastActiveDay + rules.graceDays - s.day);
        rows.push_back(std::format("{:+.1f} / {}", r.condition * 100,
            delta(r.condition - (old ? old->values[i] : 0))));
        rows.push_back(std::format("{:.2f} / {:.2f}", r.dailyLoad, rules.dailyLimit));
        rows.push_back(last ? std::format("{:.1f} h ago", (s.day - *last) * 24) : "--");
        rows.push_back(std::format("{:.1f} h", grace * 24));
        rows.push_back(r.condition >= 1 ? "Maximum" : rules.gain[i] == 0 ? "Gain off" :
            r.dailyLoad >= rules.dailyLimit ? "Daily cap" : scale == 0 ? "No energy" :
            scale < 1 ? "Low energy" : "Ready");
    }
    return rows;
}
}
