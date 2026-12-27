#include "RuntimeImpl.hpp"

namespace lp {
void Runtime::Impl::requestClear(ActorId id) {
    const auto view = views.find(id);
    const auto companion = view == views.end() ? std::nullopt : view->second.companion;
    if (!applications.put({id, std::nullopt}, appearanceService(id, companion))) warnBackpressure();
}

void Runtime::Impl::publishResults(std::size_t maximum) {
    if (publicationCursor == pendingPublication.size()) {
        pendingPublication = calculation.takeResults(maximum);
        publicationCursor = 0;
    }
    for (std::size_t checked = 0; checked < maximum && publicationCursor < pendingPublication.size(); ++checked) {
        auto& result = pendingPublication[publicationCursor];
        const auto view = views.find(result.id);
        if (view != views.end() && result.token == view->second.resultToken && view->second.desired &&
            !applications.put(result, appearanceService(result.id, view->second.companion))) {
            // The queue has not taken this result. Retry after draining
            // older requests, with eligibility and token checks repeated.
            warnBackpressure();
            break;
        }
        ++publicationCursor;
    }
}

void Runtime::Impl::project(ActorId id, View& view, RE::Actor* actor, SurvivalSample sample) {
    const bool female = actor->GetActorBase()->GetSex() == RE::SEX::kFemale;
    const auto& name = female ? config->settings.femaleProfile : config->settings.maleProfile;
    const auto* root = actor->Get3D();
    const bool changedProfile = view.profile != name;
    if (changedProfile || view.root != root) view.force = true;
    view.root = root;
    const auto source = nutritionSource(config->settings.nutrition, sample);
    const bool nutrition = source == NutritionSource::standalone || source == NutritionSource::survival;
    if (!view.resultToken || changedProfile || view.projectionToken != configToken || view.projectedNutrition != nutrition) {
        // Aliasing shared_ptr keeps the immutable configuration alive; repeat
        // captures do not revalidate the same profile on the game thread.
        auto profile = std::shared_ptr<const Profile>(config, &config->profiles.at(name));
        // Prepare the name before admission so committing it cannot allocate.
        // A refusal leaves the old name and token available for the next capture.
        auto admittedName = name;
        const auto token = ++nextProjectionToken;
        if (calculation.requestProjection(id, std::move(profile), nutrition, token, delay())) {
            view.profile = std::move(admittedName);
            view.projectionToken = configToken; view.projectedNutrition = nutrition;
            view.resultToken = token;
        } else warnBackpressure();
    }
}

ApplyDisposition Runtime::Impl::apply(const ApplyRequest& request) {
    auto* actor = RE::TESForm::LookupByID<RE::Actor>(request.id);
    if (!actor || !actor->Is3DLoaded()) return ApplyDisposition::defer;
    const auto it = views.find(request.id);
    if (it == views.end()) return ApplyDisposition::discard;
    auto& view = it->second;
    if (!actor->GetActorBase() || (view.baseId && actor->GetActorBase()->GetFormID() != view.baseId) ||
        (view.handle && actor->GetHandle().native_handle() != view.handle)) return ApplyDisposition::discard;
    if (!view.handle) { view.handle = actor->GetHandle().native_handle(); view.baseId = actor->GetActorBase()->GetFormID(); }
    const auto state = calculation.state(request.id);
    const auto policy = eligibility(actor, state.has_value(), *config);
    const bool wanted = policy == ActorEligibility::active;
    if (!request.result) {
        if (policy != ActorEligibility::excluded) return ApplyDisposition::discard;
        skee.clear(actor);
        view.clearedRoot = actor->Get3D();
        view.force = true;
        return ApplyDisposition::applied;
    }
    const auto& result = *request.result;
    if (!wanted || !state || !state->active || result.token != view.resultToken ||
        state->incarnation != result.incarnation || !result.profile) return ApplyDisposition::discard;
    const auto& currentProfile = actor->GetActorBase()->GetSex() == RE::SEX::kFemale ?
        config->settings.femaleProfile : config->settings.maleProfile;
    if (result.profile->id != currentProfile) return ApplyDisposition::discard;
    if (Clock::now() - view.applied < std::chrono::duration<double>(config->settings.morphIntervalSeconds))
        return ApplyDisposition::defer;
    const bool reset = view.force || view.root != actor->Get3D() || view.profile != currentProfile;
    skee.apply(actor, result.morphs, config->settings.morphEpsilon, reset);
    view.applied = Clock::now(); view.appliedRevision = result.revision;
    view.force = false; view.root = actor->Get3D(); view.profile = currentProfile;
    view.clearedRoot = nullptr;
    return ApplyDisposition::applied;
}

} // namespace lp
