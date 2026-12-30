#pragma once

#include "hunger/Nutrition.hpp"
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace lp {
namespace survival {
inline constexpr std::string_view plugin = "ccQDRSSE001-SurvivalMode.esl";

// Called only for a loaded provider. A missing provider and an unreadable
// enabled flag are different in automatic mode. Keep the latter fail-closed.
// The reader must verify both the local form ID and the expected editor ID.
template <class Reader>
SurvivalSample sample(Reader&& read)
{
    SurvivalSample result;
    const auto mode = read(0x826, "Survival_ModeEnabled");
    if (!mode || (*mode != 0 && *mode != 1)) {
        result.modeKnown = false;
        return result;
    }
    result.enabled = *mode != 0;
    const auto hunger = read(0x81A, "Survival_HungerNeedValue");
    const auto maximum = read(0x80C, "Survival_HungerNeedMaxValue");
    const auto stage1 = read(0x806, "Survival_HungerStage1Value");
    if (!hunger || !maximum || !stage1 ||
        !std::isfinite(*hunger) || !std::isfinite(*maximum) || !std::isfinite(*stage1) ||
        *maximum <= 0 || *hunger < 0 || *hunger > *maximum || *stage1 < 0 || *stage1 >= *maximum)
        return result;
    result.available = true;
    // The official globals are floats. Divide at their original precision.
    result.hunger = *hunger / *maximum;
    result.wellFedThreshold = *stage1 / *maximum;
    return result;
}
} // namespace survival

SurvivalSample survivalSample();
} // namespace lp
