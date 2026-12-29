#pragma once

namespace lp {
struct ActorSelection {
    bool player{true};
    bool companions{};
    bool otherNPCs{};
    bool operator==(const ActorSelection&) const = default;
};
constexpr bool selected(const ActorSelection& scope, bool player, bool companion) noexcept {
    return player ? scope.player : companion ? scope.companions : scope.otherNPCs;
}
} // namespace lp
