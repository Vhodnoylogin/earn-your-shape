#pragma once
#include "actors/Selection.hpp"
#include <cstdint>
#include <optional>
#include <span>

namespace lp {
inline constexpr std::uint32_t actorScopeRecordId = 0x4353504C; // LPSC, distinct from LPAS (actor states)
inline constexpr std::uint32_t actorScopeRecordVersion = 1;

// Menu presets are cumulative. JSON also accepts e.g. companions without
// the player. Reading the menu must never silently widen a custom scope.
enum class ActorScope : std::uint8_t { player = 0, party = 1, everyone = 2 };
constexpr std::optional<ActorScope> selectedActorScope(std::int32_t index) noexcept {
    if (index < 0 || index > 2) return {};
    return static_cast<ActorScope>(index);
}
constexpr ActorSelection actorsFor(ActorScope scope) noexcept {
    return {true, scope != ActorScope::player, scope == ActorScope::everyone};
}
constexpr std::int32_t scopeIndex(ActorSelection actors) noexcept {
    if (!actors.player || (actors.otherNPCs && !actors.companions)) return 3; // custom file
    return actors.otherNPCs ? 2 : actors.companions ? 1 : 0;
}
// No LPSC record means the installed JSON owns this setting, also for old saves.
inline bool readActorScope(std::optional<ActorScope>& choice, std::uint32_t version,
                           std::span<const std::uint8_t> bytes) noexcept {
    if (choice || version != actorScopeRecordVersion || bytes.size() != 1) return false;
    choice = selectedActorScope(bytes.front());
    return choice.has_value();
}
} // namespace lp
