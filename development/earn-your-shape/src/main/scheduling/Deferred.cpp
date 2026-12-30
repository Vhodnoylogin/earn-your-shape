#include "scheduling/DeferredImpl.hpp"

namespace lp {
Deferred::Deferred(DeferredOptions options) : impl_(std::make_unique<Impl>(options)) {}
Deferred::~Deferred() = default;
bool Deferred::requestProjection(ActorId id, std::shared_ptr<const Profile> profile, bool includeNutrition,
    std::uint64_t token, std::chrono::milliseconds delay) {
    if (!profile || profile->morphs.size() > 512) return false;
    try {
        const auto plan = bindProjection(*profile);
        if (plan != profile->projection) {
            auto bound = std::make_shared<Profile>(*profile);
            bound->projection = plan;
            profile = std::move(bound);
        }
    } catch (...) { return false; }
    std::scoped_lock lock(impl_->mutex); const auto found = impl_->actors.find(id); if (found == impl_->actors.end()) return false;
    auto& actor = found->second;
    if (!impl_->schedule(id, actor, delay)) return false;
    if (actor.profile != profile || actor.includeNutrition != includeNutrition || actor.token != token) {
        actor.profile = std::move(profile); actor.includeNutrition = includeNutrition; actor.token = token; ++actor.projectionRevision;
        impl_->discardReady(actor);
    }
    return true;
}
std::optional<DeferredState> Deferred::state(ActorId id) const {
    std::scoped_lock lock(impl_->mutex); const auto found = impl_->actors.find(id); if (found == impl_->actors.end()) return {};
    const auto& actor = found->second;
    return DeferredState{actor.checkpoint.state, actor.checkpoint.baseId, actor.checkpoint.admissionActive, actor.incarnation, actor.revision,
        actor.checkpoint.pending.size() + static_cast<std::size_t>(actor.checkpoint.pendingPause.has_value()), tailDay(actor.checkpoint)};
}
std::optional<ConditionReport> Deferred::report(ActorId id) const {
    std::scoped_lock lock(impl_->mutex);
    const auto found = impl_->actors.find(id);
    if (found == impl_->actors.end() || !found->second.history) return {};
    const auto& data = found->second.checkpoint;
    return ConditionReport{data.state, *found->second.history, data.admissionActive,
                           data.observation.value_or(SurvivalSample{})};
}
bool Deferred::setServiceClass(ActorId id, ServiceClass service) {
    if (!validServiceClass(service)) return false;
    std::scoped_lock lock(impl_->mutex);
    const auto found = impl_->actors.find(id); if (found == impl_->actors.end()) return false;
    auto& actor = found->second;
    if (actor.ready) impl_->ready.reclassify(actor.readyPosition, actor.service, service);
    if (service == ServiceClass::player && !actor.history) {
        actor.history.reset(new (std::nothrow) ConditionHistory{});
        if (actor.history) actor.history->observe(actor.checkpoint.state);
    } else if (service != ServiceClass::player) actor.history.reset();
    actor.service = service;
    return true;
}
std::vector<DeferredResult> Deferred::takeResults(std::size_t maximumChecks) {
    static_assert(std::is_nothrow_move_assignable_v<DeferredResult>);
    std::vector<DeferredResult> result;
    std::scoped_lock lock(impl_->mutex);
    if (!maximumChecks || impl_->ready.empty()) return result;
    try { result.reserve(std::min(maximumChecks, impl_->ready.size())); }
    catch (const std::bad_alloc&) { return result; }
    for (std::size_t checked = 0; checked < maximumChecks && !impl_->ready.empty(); ++checked) {
        const auto next = *impl_->ready.front();
        const auto found = impl_->actors.find(next.id);
        if (found == impl_->actors.end() || !found->second.ready) {
            impl_->ready.erase(next.position, next.service);
            continue;
        }
        auto& actor = found->second;
        if (actor.result && actor.result->token == actor.token && actor.checkpoint.admissionActive) {
            // Some standard libraries allocate even for an empty map.
            // Prepare the destination before taking ownership of the result.
            try { result.emplace_back(); }
            catch (const std::bad_alloc&) { break; }
            result.back() = std::move(*actor.result);
            impl_->ready.serviced(next.service);
        }
        impl_->discardReady(actor);
    }
    return result;
}
bool Deferred::renewActor(ActorId id) {
    std::scoped_lock lock(impl_->mutex);
    const auto found = impl_->actors.find(id); if (found == impl_->actors.end()) return false;
    auto& actor = found->second;
    // Prepare the due time before invalidating the old incarnation. Its
    // in-flight copy will be discarded and admitted history keeps its order.
    const bool hasWork = !actor.checkpoint.pending.empty() || actor.checkpoint.pendingPause;
    if (hasWork && !impl_->schedule(id, actor, std::chrono::milliseconds{0})) return false;
    if (!hasWork && actor.scheduled) { impl_->due.erase(actor.due); actor.scheduled = false; }
    actor.incarnation = ++impl_->incarnation;
    actor.inFlight = false;
    actor.profile.reset(); actor.includeNutrition = false; actor.token = 0; ++actor.projectionRevision;
    impl_->discardReady(actor);
    impl_->cv.notify_all(); return true;
}
bool Deferred::removeActor(ActorId id) {
    std::scoped_lock lock(impl_->mutex); const auto found = impl_->actors.find(id); if (found == impl_->actors.end()) return false;
    if (found->second.scheduled) impl_->due.erase(found->second.due);
    impl_->pending -= found->second.checkpoint.pending.size() + static_cast<std::size_t>(found->second.checkpoint.pendingPause.has_value());
    impl_->discardReady(found->second);
    impl_->actors.erase(found); impl_->cv.notify_all(); return true;
}
DeferredCheckpoint Deferred::snapshot() const {
    DeferredCheckpoint checkpoint; std::scoped_lock lock(impl_->mutex); checkpoint.actors.reserve(impl_->actors.size());
    for (const auto& [id, actor] : impl_->actors) { (void)id; checkpoint.actors.push_back(actor.checkpoint); }
    std::sort(checkpoint.actors.begin(), checkpoint.actors.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return checkpoint;
}
bool Deferred::restore(const DeferredCheckpoint& checkpoint) try {
    if (!checkpointValid(checkpoint, impl_->options.reservePlayer) || checkpoint.actors.size() > impl_->actorSlots()) return false;
    std::unordered_map<ActorId, Impl::Record> candidate;
    std::size_t pending{};
    for (const auto& saved : checkpoint.actors) {
        if (saved.pending.size() > impl_->options.maxEventsPerActor + 2) return false;
        Impl::Record actor;
        actor.checkpoint = saved;
        actor.selectionSequence = saved.committedSequence;
        if (saved.pendingPause) {
            actor.selectionSequence += saved.pending.size() + 1;
        } else {
            const auto last = std::find_if(saved.pending.rbegin(), saved.pending.rend(), control);
            if (last != saved.pending.rend())
                actor.selectionSequence += static_cast<std::uint64_t>(last.base() - saved.pending.begin());
        }
        candidate.emplace(saved.id, std::move(actor));
        pending += saved.pending.size() + static_cast<std::size_t>(saved.pendingPause.has_value());
    }
    const auto ordinary = candidate.size() - static_cast<std::size_t>(impl_->options.reservePlayer && candidate.contains(playerActorId));
    if (ordinary > impl_->options.maxActors || pending > impl_->options.maxEvents + impl_->actorSlots() * 3) return false;
    // Build the complete replacement schedule before replacing the old session.
    // Map iterators remain valid across swap, so each candidate already owns its
    // final due iterator without allocating inside the authoritative commit.
    Impl::Due preparedDue;
    const auto when = Clock::now();
    for (auto& [id, actor] : candidate) {
        if (actor.checkpoint.pending.empty() && !actor.checkpoint.pendingPause) continue;
        actor.due = preparedDue.emplace(when, id); actor.scheduled = true;
    }
    std::scoped_lock lock(impl_->mutex);
    for (auto& [id, actor] : candidate) { (void)id; actor.incarnation = ++impl_->incarnation; }
    ++impl_->generation; impl_->ready.clear();
    impl_->actors.swap(candidate); impl_->due.swap(preparedDue); impl_->pending = pending;
    impl_->cv.notify_all(); return true;
} catch (const std::bad_alloc&) {
    std::scoped_lock lock(impl_->mutex);
    return impl_->reject();
}
void Deferred::clear() { std::scoped_lock lock(impl_->mutex); ++impl_->generation; impl_->actors.clear(); impl_->due.clear(); impl_->ready.clear(); impl_->pending = 0; impl_->cv.notify_all(); }
DeferredStats Deferred::stats() const {
    std::scoped_lock lock(impl_->mutex);
    return {impl_->actors.size(), impl_->pending, impl_->due.size(), impl_->ready.size(), impl_->inFlight,
        impl_->commands, impl_->jobs, impl_->rejected, impl_->stale, impl_->lowPriority, impl_->computeMilliseconds,
        impl_->workerFailures};
}
void Deferred::setCalculationPaused(bool paused) { std::scoped_lock lock(impl_->mutex); impl_->paused = paused; impl_->cv.notify_all(); }
bool Deferred::waitIdle(std::chrono::milliseconds timeout) {
    std::unique_lock lock(impl_->mutex);
    return impl_->cv.wait_for(lock, timeout, [&] { return impl_->pending == 0 && impl_->due.empty() && impl_->inFlight == 0; });
}
} // namespace lp
