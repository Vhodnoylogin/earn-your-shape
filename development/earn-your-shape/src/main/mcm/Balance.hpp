#pragma once
#include "simulation/State.hpp"
#include <algorithm>
#include <optional>
#include <span>

namespace lp {
struct Balance {
    enum Field : int { gain, loss, grace, cap, storage, depletion, energy, influence, player, npc, count };
    using Values = std::array<std::uint8_t, count>;
    static constexpr Values identity{100,100,100,100,100,100,100,100,100,100};
    static constexpr std::array<Values, 3> presets{{
        {50,50,100,100,50,50,100,100,100,100}, identity,
        {150,150,100,100,150,150,100,100,100,100}
    }};
    std::uint8_t preset{1};
    Values custom{identity};
    Values values() const noexcept { return preset == 3 ? custom : presets[preset]; }
    bool set(int index, int percent) noexcept {
        if (index == -1 && percent >= 0 && percent <= 3) {
            preset = static_cast<std::uint8_t>(percent);
            return true;
        }
        if (index < 0 || index >= count || percent < 0 || percent > 200) return false;
        custom = values();
        custom[index] = static_cast<std::uint8_t>(percent);
        preset = 3;
        return true;
    }
    void apply(Rules& muscles, NutritionRules& food, bool isPlayer) const noexcept {
        const auto v = values();
        const auto actor = v[isPlayer ? player : npc] / 100.0;
        for (auto& rate : muscles.gain) rate *= actor * (v[gain] / 100.0);
        for (auto& rate : muscles.decay) rate *= actor * (v[loss] / 100.0);
        muscles.graceDays *= v[grace] / 100.0;
        muscles.dailyLimit *= v[cap] / 100.0;
        applyFood(food);
    }
    void applyFood(NutritionRules& food) const noexcept {
        const auto v = values();
        food.storage = v[storage] / 100.0;
        food.depletion = v[depletion] / 100.0;
        food.energy = v[energy] / 100.0;
        food.influence = v[influence] / 100.0;
    }
    using Bytes = std::array<std::uint8_t, count + 1>;
    Bytes encode() const noexcept {
        Bytes out{preset};
        std::copy(custom.begin(), custom.end(), out.begin() + 1);
        return out;
    }
    bool decode(std::span<const std::uint8_t> data) noexcept {
        if (data.size() != count + 1 || data.front() > 3 ||
            std::ranges::any_of(data, [](auto n) { return n > 200; })) return false;
        preset = data.front();
        std::copy(data.begin() + 1, data.end(), custom.begin());
        return true;
    }
};
}
