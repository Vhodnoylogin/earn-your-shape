#pragma once
#include "fitness/Training.hpp"

namespace lp::fitness {
// Gameplay presets, not physiological measurements. Multiply the player's
// actual regional weights. Unknown integration activities inherit the parent.
// Optional explicit muscle weights in settings use the same 0..1 units as regions.
inline MuscleWeights exerciseWeights(std::string_view name, const Regions& regions) noexcept {
    // Order follows muscleNames in Training.hpp.
    MuscleWeights share{1, 1, 1, 1, 1, 1};
    if (name == "walk")        share = {1, 1, 1, 1, 0.90, 0.35};
    else if (name == "run")    share = {1, 1, 1, 0.20, 1, 0.65};
    else if (name == "sprint") share = {1, 1, 1, 0.35, 0.85, 1};
    else if (name == "sneak")  share = {1, 1, 1, 1, 0.35, 0.85};
    else if (name == "swim")   share = {0.75, 0.80, 0.45, 1, 0.50, 0.80};
    else if (name == "melee")  share = {0.65, 0.85, 1, 0.60, 1, 1};
    else if (name == "powerAttack") share = {0.60, 1, 0.85, 0.75, 1, 1};
    else if (name == "archery") share = {1, 0.25, 0.80, 1, 1, 1};
    else if (name == "block")   share = {0.20, 1, 0.65, 0.40, 1, 1};
    // Load the elbow flexors and grip together during a hammer cycle.
    // Forearm-only emphasis added face reversals in the HIMBO flexion probe.
    else if (name == "smithing") share = {1, 0.70, 1, 0.35, 1, 1};
    for (std::size_t i = 0; i < muscleCount; ++i) share[i] *= regions[parentIndex(i)];
    return share;
}
} // namespace lp::fitness
