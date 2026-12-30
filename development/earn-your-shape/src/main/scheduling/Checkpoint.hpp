#pragma once
#include "scheduling/Deferred.hpp"

namespace lp::queue {
inline constexpr std::size_t maxEvents = 16384;
inline constexpr std::size_t maxBytes = 32 * 1024 * 1024;
// Compact JSON objects are <1024 bytes each even with longest binary64 literals.
// Keep an extra MiB for the envelope, metadata and one separately charged
// player record. Commands for the player still count against the shared budget.
inline constexpr std::size_t chargedBytes = 1024, payloadBudget = maxBytes - 1024 * 1024;
bool commandValid(const DeferredCommand& command);
inline bool fitsInterval(const DeferredCommand& command, double tail, ActorId actor) noexcept {
    return command.day >= tail && (command.kind != CommandKind::fastTravel ||
        (actor == playerActorId && command.units <= command.day - tail));
}
bool checkpointValid(const DeferredCheckpoint& checkpoint, bool reservePlayer);
inline bool control(const DeferredCommand& c) { return c.kind == CommandKind::pause || c.kind == CommandKind::resume; }
inline double tailDay(const ActorCheckpoint& actor) {
    if (actor.pendingPause) return actor.pendingPause->day;
    return actor.pending.empty() ? actor.state.day : actor.pending.back().day;
}
} // namespace lp::queue
