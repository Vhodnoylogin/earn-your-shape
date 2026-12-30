#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
void Runtime::Impl::rejectOrigin(const ObservationOrigin& origin) {
    if (origin.state == OriginState::unknown) ++unknownOriginRejections; else ++staleOriginRejections;
    const auto now = Clock::now();
    if (now - lastOriginWarning < std::chrono::seconds(10)) return;
    lastOriginWarning = now;
    SKSE::log::warn("Event participant not admitted: unknown form origin={}, ineligible/stale origin={}; no retrospective classification",
        unknownOriginRejections, staleOriginRejections);
}

void Runtime::Impl::invalidateOrigins(ActorId id) {
    if (id == playerID) travel = {};
    inbox.invalidateOrigins(id);
    if (const auto it = views.find(id); it != views.end()) lp::invalidate(it->second.receiptOrigin);
}

ObservationOrigin Runtime::Impl::cachedOrigin(ActorId id) const {
    const auto it = views.find(id);
    return it == views.end() ? ObservationOrigin{} : it->second.receiptOrigin;
}

bool Runtime::Impl::stampOrigins(Observation& receipt) {
    receipt.actorOrigin = cachedOrigin(receipt.actor);
    receipt.targetOrigin = receipt.target ? cachedOrigin(receipt.target) : ObservationOrigin{};
    const bool defender = receipt.kind == ObservationKind::hit && receipt.blocked && receipt.target != receipt.actor &&
        eligible(receipt.targetOrigin);
    if (eligible(receipt.actorOrigin) || defender) return true;
    rejectOrigin(receipt.actor ? receipt.actorOrigin : receipt.targetOrigin);
    return false;
}

ObservationOrigin Runtime::Impl::observeOrigin(RE::Actor* actor) {
    if (!actor) return {};
    const auto id = actor->GetFormID();
    const auto it = views.find(id);
    if (it == views.end()) return {};
    auto& view = it->second;
    const auto* base = actor->GetActorBase(); const auto* race = actor->GetRace();
    if (!base || !race) { invalidateOrigins(id); return view.receiptOrigin; }
    const bool identity = (!view.baseId || view.baseId == base->GetFormID()) &&
        (!view.handle || view.handle == actor->GetHandle().native_handle());
    const bool wanted = identity && view.desired && usable(actor) &&
        eligibility(actor, true, *config) == ActorEligibility::active;
    const ObservationOrigin current{wanted ? OriginState::eligible : OriginState::ineligible,
        base->GetFormID(), race->GetFormID()};
    if (view.receiptOrigin.state != OriginState::unknown && view.receiptOrigin != current)
        invalidateOrigins(id);
    view.receiptOrigin = current;
    return current;
}

bool Runtime::Impl::acceptOrigin(const ObservationOrigin& captured, RE::Actor* actor) {
    const auto current = observeOrigin(actor);
    if (sameEligibleOrigin(captured, current)) return true;
    rejectOrigin(captured); return false;
}
RE::BSEventNotifyControl Runtime::ProcessEvent(const RE::TESHitEvent* event, RE::BSTEventSource<RE::TESHitEvent>*) {
    const auto epoch = impl_->generation.load();
    if (!event || !impl_->ready) return RE::BSEventNotifyControl::kContinue;
    // Event sources provide no game timestamp. Copy scalar receipts only; use
    // the last safe clock/pause sample. A later paused pump cannot erase a hit
    // already waiting on numerical backpressure.
    Observation receipt;
    receipt.actor = event->cause ? event->cause->GetFormID() : 0;
    receipt.target = event->target ? event->target->GetFormID() : 0;
    receipt.source = event->source;
    receipt.blocked = event->flags.all(RE::TESHitEvent::Flag::kHitBlocked);
    receipt.power = event->flags.all(RE::TESHitEvent::Flag::kPowerAttack);
    receipt.bash = event->flags.all(RE::TESHitEvent::Flag::kBashAttack);
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->ready || epoch != impl_->generation || !impl_->config || !impl_->config->settings.enabled || impl_->wasPaused)
        return RE::BSEventNotifyControl::kContinue;
    const auto& scope = impl_->config->settings.actors;
    if (!scope.otherNPCs && !scope.companions &&
        (!scope.player || (receipt.actor != playerID && receipt.target != playerID))) return RE::BSEventNotifyControl::kContinue;
    receipt.day = impl_->sessionClock.day();
    if (!impl_->stampOrigins(receipt)) return RE::BSEventNotifyControl::kContinue;
    if (!impl_->inbox.push(std::move(receipt))) impl_->warnBackpressure();
    return RE::BSEventNotifyControl::kContinue;
}
RE::BSEventNotifyControl Runtime::ProcessEvent(const RE::TESEquipEvent* event, RE::BSTEventSource<RE::TESEquipEvent>*) {
    const auto epoch = impl_->generation.load();
    if (!event || !event->equipped || !event->actor || !impl_->ready) return RE::BSEventNotifyControl::kContinue;
    Observation receipt;
    receipt.kind = ObservationKind::food; receipt.actor = event->actor->GetFormID(); receipt.source = event->baseObject;
    std::scoped_lock lock(impl_->mutex);
    if (!impl_->ready || epoch != impl_->generation || !impl_->config || !impl_->config->settings.enabled ||
        impl_->config->settings.nutrition.mode == NutritionMode::off) return RE::BSEventNotifyControl::kContinue;
    const auto& scope = impl_->config->settings.actors;
    if (receipt.actor == playerID ? !scope.player : !scope.otherNPCs && !scope.companions) return RE::BSEventNotifyControl::kContinue;
    receipt.day = impl_->sessionClock.day();
    receipt.foodRules = impl_->config->settings.nutrition;
    if (!impl_->stampOrigins(receipt)) return RE::BSEventNotifyControl::kContinue;
    if (!impl_->inbox.push(std::move(receipt))) impl_->warnBackpressure();
    return RE::BSEventNotifyControl::kContinue;
}
RE::BSEventNotifyControl Runtime::ProcessEvent(const RE::TESSwitchRaceCompleteEvent* event,
    RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) {
    const auto epoch = impl_->generation.load();
    if (!event || !event->subject) return RE::BSEventNotifyControl::kContinue;
    // Owned event reference; GetFormID is an inline scalar field read in the pinned SDK.
    // Never query current race, actor state, selection or engine services here.
    const auto id = event->subject->GetFormID();
    std::scoped_lock lock(impl_->mutex);
    if (mayInvalidateNotifiedOrigins(impl_->ready, impl_->starting, epoch, impl_->generation))
        impl_->invalidateOrigins(id);
    return RE::BSEventNotifyControl::kContinue;
}
} // namespace lp
