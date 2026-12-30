#include "scheduling/Observation.hpp"
#include "scheduling/Deferred.hpp"
#include "common/Validation.hpp"
#include <algorithm>
#include <cmath>

namespace lp {
namespace {
bool utf8(std::string_view text) noexcept {
    std::uint32_t point{}, minimum{};
    unsigned continuation{};
    for (const unsigned char byte : text) {
        if (continuation) {
            if ((byte & 0xC0u) != 0x80u) return false;
            point = (point << 6) | (byte & 0x3Fu);
            if (!--continuation && (point < minimum || point > 0x10FFFFu ||
                (point >= 0xD800u && point <= 0xDFFFu))) return false;
        } else if (byte < 0x80u) {
            if (!byte) return false;
        } else if (byte >= 0xC2u && byte <= 0xDFu) {
            point = byte & 0x1Fu; minimum = 0x80u; continuation = 1;
        } else if (byte >= 0xE0u && byte <= 0xEFu) {
            point = byte & 0x0Fu; minimum = 0x800u; continuation = 2;
        } else if (byte >= 0xF0u && byte <= 0xF4u) {
            point = byte & 0x07u; minimum = 0x10000u; continuation = 3;
        } else return false;
    }
    return continuation == 0;
}

} // namespace

bool valid(const ObservationOrigin& origin) noexcept {
    switch (origin.state) {
    case OriginState::unknown: return !origin.base && !origin.race;
    case OriginState::eligible:
    case OriginState::ineligible: return origin.base && origin.race;
    case OriginState::invalidated: return (!origin.base) == (!origin.race);
    }
    return false;
}
bool eligible(const ObservationOrigin& origin) noexcept {
    return origin.state == OriginState::eligible && valid(origin);
}
bool sameEligibleOrigin(const ObservationOrigin& captured, const ObservationOrigin& current) noexcept {
    return eligible(captured) && eligible(current) && captured == current;
}
void invalidate(ObservationOrigin& origin) noexcept {
    origin.state = OriginState::invalidated;
}
bool valid(const Observation& observation) noexcept {
    if (!valid(observation.actorOrigin) || !valid(observation.targetOrigin) ||
        (observation.travel.has_value() != (observation.kind == ObservationKind::fastTravel)) ||
        (observation.foodSample && (observation.kind != ObservationKind::food || !valid(*observation.foodSample))) ||
        (observation.foodRules && (observation.kind != ObservationKind::food || !valid(*observation.foodRules))) ||
        (!observation.actor && observation.actorOrigin.state != OriginState::unknown) ||
        (!observation.target && observation.targetOrigin.state != OriginState::unknown) ||
        (observation.day != -1.0 && !detail::validDay(observation.day)) ||
        !std::isfinite(observation.units) || observation.units <= 0 ||
        (observation.kind != ObservationKind::fastTravel && observation.units > 10000))
        return false;
    switch (observation.kind) {
    case ObservationKind::hit:
        return (observation.actor || observation.target) && observation.activity.empty() && observation.units == 1;
    case ObservationKind::food:
        return observation.actor && observation.source && !observation.target &&
            !observation.blocked && !observation.power && !observation.bash &&
            observation.activity.empty() && observation.units == 1;
    case ObservationKind::activity:
        return observation.actor && !observation.target && !observation.source &&
            !observation.blocked && !observation.power && !observation.bash &&
            !observation.activity.empty() && observation.activity.size() <= 128 && utf8(observation.activity);
    case ObservationKind::fastTravel:
        return observation.actor == playerActorId && !observation.target && !observation.source &&
            !observation.blocked && !observation.power && !observation.bash &&
            observation.activity.empty() && observation.day >= observation.units &&
            travelRate(observation.travel->inactivityPercent).has_value();
    }
    return false;
}

bool ObservationInbox::push(Observation observation) {
    if (pending_.size() >= capacity || !valid(observation)) return false;
    const auto actor = observation.actor;
    const auto target = observation.target != actor ? observation.target : 0;
    bool actorCounted{}, targetCounted{};
    const auto undo = [&](std::uint32_t id) {
        const auto found = counts_.find(id);
        if (!--found->second) counts_.erase(found);
    };
    try {
        if (actor) { ++counts_[actor]; actorCounted = true; }
        if (target) { ++counts_[target]; targetCounted = true; }
        pending_.push_back(std::move(observation));
    } catch (...) {
        if (actorCounted) undo(actor);
        if (targetCounted) undo(target);
        throw;
    }
    return true;
}
std::vector<Observation> ObservationInbox::pop(std::size_t maximum) {
    maximum = std::min(maximum, pending_.size());
    std::vector<Observation> result;
    result.reserve(maximum);
    while (result.size() < maximum) {
        result.push_back(pending_.front());
        acknowledgeFront();
    }
    return result;
}
void ObservationInbox::acknowledgeFront() noexcept {
    const auto& observation = pending_.front();
    const auto decrement = [&](std::uint32_t id) {
        if (!id) return;
        const auto found = counts_.find(id);
        if (!--found->second) counts_.erase(found);
    };
    decrement(observation.actor);
    if (observation.target != observation.actor) decrement(observation.target);
    pending_.pop_front();
}
std::vector<Observation> ObservationInbox::snapshot() const {
    return {pending_.begin(), pending_.end()};
}
bool ObservationInbox::restore(std::span<const Observation> observations) {
    if (observations.size() > capacity ||
        !std::all_of(observations.begin(), observations.end(), [](const auto& value) { return valid(value); }))
        return false;
    std::deque<Observation> candidate(observations.begin(), observations.end());
    std::unordered_map<std::uint32_t, std::size_t> counts;
    for (const auto& observation : observations) {
        if (observation.actor) ++counts[observation.actor];
        if (observation.target && observation.target != observation.actor) ++counts[observation.target];
    }
    pending_.swap(candidate);
    counts_.swap(counts);
    return true;
}
bool ObservationInbox::stampUnassigned(double day) noexcept {
    if (!detail::validDay(day)) return false;
    for (auto& observation : pending_)
        if (observation.day == -1.0) observation.day = day;
    return true;
}
bool ObservationInbox::freezeFoodSample(const SurvivalSample& sample) noexcept {
    if (pending_.empty() || pending_.front().kind != ObservationKind::food || !valid(sample)) return false;
    auto& frozen = pending_.front().foodSample;
    if (!frozen) frozen = sample;
    return true;
}
bool ObservationInbox::prepareFood(DeferredCommand& boundary) noexcept {
    if (pending_.empty() || pending_.front().kind != ObservationKind::food) return false;
    auto& meal = pending_.front();
    const auto rules = meal.foodRules.value_or(boundary.nutrition);
    if (!valid(rules) || !freezeFoodSample(boundary.sample)) return false;
    meal.foodRules = rules;
    boundary.kind = CommandKind::food;
    boundary.nutrition = rules;
    boundary.units = rules.foodPortion;
    boundary.sample = *meal.foodSample;
    return true;
}
bool ObservationInbox::canRefreshFoodSurvival(const DeferredCommand& meal, const DeferredCommand& current) const noexcept {
    return !pending_.empty() && pending_.front().kind == ObservationKind::food &&
        meal.sample != current.sample && meal.day <= current.day &&
        (meal.day == current.day || pendingFor(pending_.front().actor) == 1);
}
std::size_t ObservationInbox::pendingFor(std::uint32_t actor) const noexcept {
    const auto found = counts_.find(actor);
    return found == counts_.end() ? 0 : found->second;
}
std::size_t ObservationInbox::invalidateOrigins(std::uint32_t actor) noexcept {
    if (!actor) return 0;
    std::size_t changed{};
    for (auto& receipt : pending_) {
        const auto mark = [&](std::uint32_t id, ObservationOrigin& origin) {
            if (id == actor && origin.state != OriginState::invalidated) { invalidate(origin); ++changed; }
        };
        mark(receipt.actor, receipt.actorOrigin); mark(receipt.target, receipt.targetOrigin);
    }
    return changed;
}
} // namespace lp
