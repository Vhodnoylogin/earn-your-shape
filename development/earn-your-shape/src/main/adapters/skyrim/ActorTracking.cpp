#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
void Runtime::Impl::observeRole(ActorId id, View& view, bool companion) {
    if (view.companion == companion) return;
    if (id != playerID) {
        if (companion) companions.insert(id); else companions.erase(id);
    }
    view.companion = companion;
    const auto service = appearanceService(id, view.companion);
    calculation.setServiceClass(id, service);
    applications.setServiceClass(id, service);
}

void Runtime::Impl::transition(ActorId id, View& view, ActorEligibility policy, double day) {
    const bool active = policy == ActorEligibility::active;
    const auto state = calculation.state(id);
    if (!state || state->active == active) { view.desired = active; return; }
    auto command = boundary(std::max(day, state->tailDay), id);
    command.kind = active ? CommandKind::resume : CommandKind::pause;
    bool admitted = calculation.setActive(id, active, command, delay());
    if (!admitted && !active) admitted = calculation.deferPause(id, command, delay());
    if (!admitted) {
        warnBackpressure();
        view.desired = state->active;
        return; // a refused resume has not changed eligibility or its clock
    }
    view.desired = active;
    view.movement.reset();
    view.force = true;
    // Invalidate results already taken from Deferred or queued for RaceMenu.
    view.resultToken = 0;
    if (policy == ActorEligibility::excluded) requestClear(id);
}

void Runtime::Impl::pauseIneligiblePendingActor(ActorId id, View& view, RE::Actor* actor, double day) {
    // A raw receipt can prevent observation for an entire capture pass.
    // Do not infer movement across an interval whose endpoints were skipped.
    view.movement.reset();
    if (actor) observeRole(id, view, actor->IsPlayerTeammate());
    (void)observeOrigin(actor);
    const auto state = calculation.state(id);
    const auto policy = actor ? eligibility(actor, state.has_value(), *config) :
        unresolvedEligibility(config->settings, id, view.companion, state && state->active);
    if (policy == ActorEligibility::active) return;
    if (!actor) invalidateOrigins(id);
    // Earlier raw receipts keep their FIFO positions and timestamps. This
    // actor's now-ineligible origins cannot receive credit, so its durable
    // OFF cutoff need not wait for an unrelated actor's numerical pressure.
    // Resume and ordinary time advancement still wait behind the receipts.
    transition(id, view, policy, day);
}

bool Runtime::Impl::canTrackNewActor(ActorId id) const {
    const auto count = views.size();
    return count < maxOrdinaryActors ||
        (count == maxOrdinaryActors && (id == playerID || views.contains(playerID)));
}

Runtime::Impl::View* Runtime::Impl::observeIdentity(RE::Actor* actor, double day) {
    if (!actor || !actor->GetActorBase()) return nullptr;
    const auto id = actor->GetFormID();
    const auto baseId = actor->GetActorBase()->GetFormID();
    const auto handle = actor->GetHandle().native_handle();
    const bool companion = actor->IsPlayerTeammate();
    auto state = calculation.state(id);
    auto found = views.find(id);
    if (state && state->baseId && state->baseId != baseId) {
        invalidateOrigins(id);
        // A different reference base cannot inherit the previous body state.
        calculation.removeActor(id);
        applications.remove(id);
        if (found != views.end()) {
            found->second = View{};
            found->second.baseId = baseId;
            found->second.handle = handle;
            requestClear(id);
        }
        state.reset();
        SKSE::log::warn("Retired changed actor incarnation {:08X}", id);
    } else if (state && found != views.end() && found->second.handle && found->second.handle != handle) {
        invalidateOrigins(id);
        // Engine weak handles are transient. Rebinding a stable saved reference
        // preserves physiology/events while invalidating old numerical jobs.
        if (!calculation.renewActor(id)) { warnBackpressure(); return nullptr; }
        found->second = View{};
    }
    if (!state) {
        if (!actor->Is3DLoaded() || eligibility(actor, false, *config) != ActorEligibility::active) return nullptr;
        if (found == views.end() && !canTrackNewActor(id)) { warnBackpressure(); return nullptr; }
        if (!calculation.addActor(id, initialState(day), true, baseId)) { warnBackpressure(); return nullptr; }
        calculation.setServiceClass(id, appearanceService(id, companion));
    }
    auto [it, inserted] = views.try_emplace(id);
    auto& view = it->second;
    if (inserted) tracked.push_back(id);
    view.handle = handle;
    view.baseId = baseId;
    observeRole(id, view, companion);
    const auto policy = eligibility(actor, true, *config);
    transition(id, view, policy, day);
    if (policy == ActorEligibility::excluded && actor->Is3DLoaded() && view.clearedRoot != actor->Get3D())
        requestClear(id);
    (void)observeOrigin(actor);
    return &view;
}

void Runtime::Impl::clearExcluded(RE::Actor* actor) {
    if (!actor || !actor->GetActorBase() || !actor->Is3DLoaded() || !skee.available()) return;
    const auto id = actor->GetFormID();
    if (eligibility(actor, calculation.state(id).has_value(), *config) != ActorEligibility::excluded) return;
    auto found = views.find(id);
    if (found == views.end()) {
        if (!canTrackNewActor(id) || !skee.hasOwned(actor)) return;
        found = views.try_emplace(id).first;
        tracked.push_back(id);
    }
    auto& view = found->second;
    view.baseId = actor->GetActorBase()->GetFormID();
    view.handle = actor->GetHandle().native_handle();
    observeRole(id, view, actor->IsPlayerTeammate());
    if (view.clearedRoot != actor->Get3D()) requestClear(id);
}

} // namespace lp
