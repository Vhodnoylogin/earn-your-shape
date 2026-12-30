#include "scheduling/DeferredImpl.hpp"

namespace lp {
bool Deferred::addActor(ActorId id, const State& stateValue, bool active, std::uint32_t baseId) {
    if (!id || !valid(stateValue)) return false;
    std::scoped_lock lock(impl_->mutex);
    if (impl_->actors.contains(id)) return impl_->reject();
    if (!impl_->options.reservePlayer || id != playerActorId) {
        const auto ordinary = impl_->chargedActors();
        if (ordinary >= impl_->options.maxActors || (ordinary + impl_->pending + 1) * chargedBytes >
            payloadBudget - impl_->actorSlots() * 3 * chargedBytes) return impl_->reject();
    }
    Impl::Record record; record.checkpoint.id = id; record.checkpoint.baseId = baseId; record.checkpoint.state = stateValue;
    record.checkpoint.active = active; record.checkpoint.admissionActive = active; record.checkpoint.pauseDay = stateValue.day;
    record.incarnation = impl_->incarnation + 1;
    try { impl_->actors.emplace(id, std::move(record)); }
    catch (const std::bad_alloc&) { return impl_->reject(); }
    ++impl_->incarnation; return true;
}
bool Deferred::enqueue(ActorId id, const DeferredCommand& command, std::chrono::milliseconds delay) {
    if (!control(command)) {
        const ActorCommand entry{id, command};
        return enqueueBatch(std::span<const ActorCommand>{&entry, 1}, delay);
    }
    // Preserve the existing single-command control contract. Batch action
    // receipts cannot change selection; the named selection APIs remain preferred.
    if (!commandValid(command)) return false;
    std::scoped_lock lock(impl_->mutex); const auto found = impl_->actors.find(id);
    return found != impl_->actors.end() && impl_->admit(id, found->second, command, delay);
}
bool Deferred::enqueueMovement(ActorId id, const DeferredCommand& command, std::chrono::milliseconds delay) {
    if (command.kind != CommandKind::activity || command.units <= 0 || !commandValid(command)) return false;
    std::scoped_lock lock(impl_->mutex);
    const auto found = impl_->actors.find(id);
    return found != impl_->actors.end() && impl_->admit(id, found->second, command, delay, true);
}
bool Deferred::enqueueBatch(std::span<const ActorCommand> commands, std::chrono::milliseconds delay) try {
    if (commands.size() > impl_->options.maxEvents) return false;
    for (const auto& entry : commands)
        if (!entry.id || control(entry.command) || !commandValid(entry.command)) return false;
    std::scoped_lock lock(impl_->mutex);
    if (commands.empty()) return true;
    // Keep the common one-recipient path allocation-free beyond the existing
    // queue/schedule storage. Both public entry points share its admission rules.
    if (commands.size() == 1) {
        const auto& entry = commands.front();
        const auto found = impl_->actors.find(entry.id);
        return found != impl_->actors.end() && impl_->admit(entry.id, found->second, entry.command, delay);
    }
    const auto count = commands.size();
    const auto budget = impl_->ordinaryBudget();
    const auto limit = impl_->ordinaryEventLimit();
    if (impl_->pending > limit || count > limit - impl_->pending ||
        (impl_->chargedActors() + impl_->pending + count) * chargedBytes > budget) return impl_->reject();
    struct Projected {
        Impl::Record* record{};
        std::size_t added{};
        double day{};
    };
    std::unordered_map<ActorId, Projected> projected;
    projected.reserve(std::min(count, impl_->actors.size()));
    for (const auto& entry : commands) {
        auto found = projected.find(entry.id);
        if (found == projected.end()) {
            const auto actor = impl_->actors.find(entry.id);
            if (actor == impl_->actors.end()) return impl_->reject();
            auto& checkpoint = actor->second.checkpoint;
            if (!checkpoint.admissionActive || checkpoint.pendingPause) return impl_->reject();
            found = projected.emplace(entry.id, Projected{&actor->second, 0, tailDay(checkpoint)}).first;
        }
        auto& next = found->second;
        const auto& checkpoint = next.record->checkpoint;
        if (!fitsInterval(entry.command, next.day, entry.id) || checkpoint.pending.size() + next.added >= impl_->ordinaryActorLimit() ||
            checkpoint.pending.size() + next.added >= std::numeric_limits<std::uint64_t>::max() - checkpoint.committedSequence)
            return impl_->reject();
        ++next.added;
        next.day = entry.command.day;
    }
    // Allocate all storage before changing a checkpoint or due entry. Commands
    // contain only value fields; copies cannot fail once vector capacity exists.
    // Prepared multimap nodes transfer into the live schedule without allocation.
    static_assert(std::is_nothrow_copy_constructible_v<DeferredCommand>);
    Impl::Due preparedDue;
    const auto when = Clock::now() + std::max(delay, std::chrono::milliseconds{0});
    for (auto& [id, next] : projected) {
        auto& actor = *next.record;
        auto& events = actor.checkpoint.pending;
        const auto required = events.size() + next.added;
        if (required > events.capacity()) events.reserve(std::max(required, events.capacity() * 2));
        const auto deadline = std::max(actor.retryAfter, when);
        if (!actor.scheduled || actor.due->first > deadline) preparedDue.emplace(deadline, id);
    }
    for (const auto& entry : commands) projected.at(entry.id).record->checkpoint.pending.push_back(entry.command);
    impl_->pending += count;
    while (!preparedDue.empty()) {
        auto node = preparedDue.extract(preparedDue.begin());
        auto& actor = *projected.at(node.mapped()).record;
        if (actor.scheduled) impl_->due.erase(actor.due);
        actor.due = impl_->due.insert(std::move(node));
        actor.scheduled = true;
    }
    impl_->cv.notify_all();
    return true;
} catch (const std::bad_alloc&) {
    std::scoped_lock lock(impl_->mutex);
    return impl_->reject();
}
bool Deferred::setActive(ActorId id, bool active, DeferredCommand boundary, std::chrono::milliseconds delay) {
    boundary.kind = active ? CommandKind::resume : CommandKind::pause;
    if (!commandValid(boundary)) return false;
    std::scoped_lock lock(impl_->mutex); const auto found = impl_->actors.find(id);
    if (found == impl_->actors.end()) return false;
    if (found->second.checkpoint.admissionActive == active) return true;
    return impl_->admit(id, found->second, boundary, delay);
}
bool Deferred::setActiveBatch(std::span<const SelectionChange> changes, std::chrono::milliseconds delay) try {
    if (changes.size() > impl_->actorSlots()) return false;
    std::unordered_set<ActorId> ids;
    for (const auto& change : changes) {
        auto c = change.boundary; c.kind = change.active ? CommandKind::resume : CommandKind::pause;
        if (!ids.insert(change.id).second || !commandValid(c)) return false;
    }
    std::scoped_lock lock(impl_->mutex);
    auto projectedPending = impl_->pending;
    const auto ordinary = impl_->chargedActors();
    for (const auto& change : changes) {
        const auto found = impl_->actors.find(change.id); if (found == impl_->actors.end()) return impl_->reject();
        const auto& actor = found->second.checkpoint;
        if (actor.admissionActive == change.active) continue;
        if (actor.pendingPause || change.boundary.day < tailDay(actor) || actor.pending.size() >= impl_->options.maxEventsPerActor + 2 ||
            actor.pending.size() >= std::numeric_limits<std::uint64_t>::max() - actor.committedSequence) return impl_->reject();
        ++projectedPending;
        if (projectedPending > impl_->options.maxEvents + impl_->actorSlots() * 2 ||
            (ordinary + projectedPending) * chargedBytes > payloadBudget - impl_->actorSlots() * chargedBytes) return impl_->reject();
    }
    // Prepare every allocation before publishing any selection. A later actor's
    // vector or due-node allocation must not partially change this batch.
    static_assert(std::is_nothrow_copy_constructible_v<DeferredCommand>);
    Impl::Due preparedDue;
    const auto when = Clock::now() + std::max(delay, std::chrono::milliseconds{0});
    for (const auto& change : changes) {
        auto& actor = impl_->actors.at(change.id);
        if (actor.checkpoint.admissionActive == change.active) continue;
        auto& events = actor.checkpoint.pending;
        if (events.size() == events.capacity()) events.reserve(std::max(events.size() + 1, events.capacity() * 2));
        const auto deadline = std::max(actor.retryAfter, when);
        if (!actor.scheduled || actor.due->first > deadline) preparedDue.emplace(deadline, change.id);
    }
    for (const auto& change : changes) {
        auto& actor = impl_->actors.at(change.id); if (actor.checkpoint.admissionActive == change.active) continue;
        auto c = change.boundary; c.kind = change.active ? CommandKind::resume : CommandKind::pause;
        actor.checkpoint.pending.push_back(c); ++impl_->pending;
        impl_->acceptSelection(actor, change.active);
    }
    while (!preparedDue.empty()) {
        auto node = preparedDue.extract(preparedDue.begin());
        auto& actor = impl_->actors.at(node.mapped());
        if (actor.scheduled) impl_->due.erase(actor.due);
        actor.due = impl_->due.insert(std::move(node)); actor.scheduled = true;
    }
    impl_->cv.notify_all();
    return true;
} catch (const std::bad_alloc&) {
    std::scoped_lock lock(impl_->mutex);
    return impl_->reject();
}
bool Deferred::deferPause(ActorId id, DeferredCommand boundary, std::chrono::milliseconds delay) {
    boundary.kind = CommandKind::pause; if (!commandValid(boundary)) return false;
    std::scoped_lock lock(impl_->mutex); const auto found = impl_->actors.find(id); if (found == impl_->actors.end()) return false;
    auto& actor = found->second;
    if (!actor.checkpoint.admissionActive) return true;
    if (actor.checkpoint.pendingPause || boundary.day < tailDay(actor.checkpoint) ||
        actor.checkpoint.pending.size() >= std::numeric_limits<std::uint64_t>::max() - actor.checkpoint.committedSequence ||
        impl_->pending >= impl_->options.maxEvents + impl_->actorSlots() * 3 ||
        (impl_->chargedActors() + impl_->pending + 1) * chargedBytes > payloadBudget) return impl_->reject();
    if (!impl_->schedule(id, actor, delay)) return false;
    static_assert(std::is_nothrow_copy_constructible_v<DeferredCommand> && std::is_nothrow_copy_assignable_v<DeferredCommand>);
    actor.checkpoint.pendingPause = boundary; ++impl_->pending;
    impl_->acceptSelection(actor, false);
    return true;
}
} // namespace lp
