#pragma once

#include "simulation/State.hpp"
#include "fitness/FastTravel.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace lp {
using ActorId = std::uint32_t;
inline constexpr ActorId playerActorId = 0x14;
inline constexpr std::size_t maxOrdinaryActors = 4096;
enum class CommandKind : std::uint8_t { advance, activity, food, pause, resume, fastTravel };
// Resolved immutable rules belong to the admitted event, including across reload/save.
struct DeferredCommand {
    CommandKind kind{CommandKind::advance};
    double day{};
    double units{};
    Rules rules;
    NutritionRules nutrition;
    Activity activity;
    SurvivalSample sample;
    TravelPolicy travel; // fastTravel stores game days in units and the resolved walk in activity
};
struct ActorCheckpoint {
    ActorId id{};
    std::uint32_t baseId{}; // save-remappable identity metadata, never dereferenced here
    State state;
    std::optional<SurvivalSample> observation;
    bool active{true}; // committed selection state
    bool admissionActive{true}; // includes pending pause/resume commands
    double pauseDay{};
    std::uint64_t committedSequence{};
    std::vector<DeferredCommand> pending;
    std::optional<DeferredCommand> pendingPause; // durable emergency cutoff, after pending prefix
};

struct DeferredState {
    State state;
    std::uint32_t baseId{};
    bool active{};
    std::uint64_t incarnation{}, revision{};
    std::size_t pending{};
    double tailDay{}; // original timestamp of last admitted event/cutoff
};
} // namespace lp
