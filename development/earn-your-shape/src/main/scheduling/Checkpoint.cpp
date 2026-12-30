#include "scheduling/Checkpoint.hpp"
#include "common/Validation.hpp"
#include <limits>
#include <unordered_set>

namespace lp::queue {
bool commandValid(const DeferredCommand& c) {
    if (c.kind < CommandKind::advance || c.kind > CommandKind::fastTravel || !detail::validDay(c.day) ||
        !std::isfinite(c.units) || c.units < 0 || !valid(c.rules) || !valid(c.nutrition) || !valid(c.sample)) return false;
    if (c.kind == CommandKind::food && (c.units <= 0 || c.units > c.nutrition.maxMeal)) return false;
    if (!std::isfinite(c.activity.scale) || c.activity.scale <= 0 || !std::isfinite(c.activity.energyPerUnit) || c.activity.energyPerUnit < 0) return false;
    for (const auto weight : c.activity.weights) if (!std::isfinite(weight) || weight < 0) return false;
    if (c.kind == CommandKind::fastTravel)
        return c.units > 0.0 && travelRate(c.travel.inactivityPercent).has_value() &&
            std::isfinite(360.0 * c.activity.scale);
    return c.kind != CommandKind::activity || (c.units <= 10000 &&
        std::isfinite(c.units * c.activity.scale) && std::isfinite(c.units * c.activity.energyPerUnit));
}
bool checkpointValid(const DeferredCheckpoint& checkpoint, bool reservePlayer) {
    const auto slots = maxOrdinaryActors + static_cast<std::size_t>(reservePlayer);
    if (checkpoint.actors.size() > slots) return false;
    std::unordered_set<ActorId> ids;
    std::size_t total{};
    for (const auto& actor : checkpoint.actors) {
        if (!actor.id || !ids.insert(actor.id).second || !valid(actor.state) || !detail::validDay(actor.pauseDay) ||
            actor.pauseDay > actor.state.day || (actor.observation && !valid(*actor.observation)) ||
            actor.pending.size() > 1026 || actor.pending.size() + static_cast<std::size_t>(actor.pendingPause.has_value()) >
                std::numeric_limits<std::uint64_t>::max() - actor.committedSequence) return false;
        bool active = actor.active;
        double day = actor.state.day;
        for (const auto& c : actor.pending) {
            if (!commandValid(c) || !fitsInterval(c, day, actor.id)) return false;
            if (c.kind == CommandKind::resume) { if (active) return false; active = true; }
            else { if (!active) return false; if (c.kind == CommandKind::pause) active = false; }
            day = c.day;
        }
        if (actor.pendingPause) {
            if (!active || !commandValid(*actor.pendingPause) || actor.pendingPause->kind != CommandKind::pause || actor.pendingPause->day < day) return false;
            active = false;
        }
        if (active != actor.admissionActive) return false;
        total += actor.pending.size() + static_cast<std::size_t>(actor.pendingPause.has_value());
        if (total > maxEvents + slots * 3) return false;
    }
    const auto ordinary = checkpoint.actors.size() - static_cast<std::size_t>(reservePlayer && ids.contains(playerActorId));
    return ordinary <= maxOrdinaryActors && (ordinary + total) * chargedBytes <= payloadBudget;
}
} // namespace lp::queue
