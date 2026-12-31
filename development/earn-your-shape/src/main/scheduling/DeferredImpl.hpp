#pragma once
#include "scheduling/Checkpoint.hpp"
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
namespace lp {
using namespace queue;
using Clock = std::chrono::steady_clock;
struct Deferred::Impl {
    using Due = std::multimap<Clock::time_point, ActorId>;
    struct Record {
        ActorCheckpoint checkpoint;
        std::unique_ptr<ConditionHistory> history;
        std::uint64_t incarnation{}, revision{};
        std::uint64_t selectionSequence{};
        std::shared_ptr<const Profile> profile;
        bool includeNutrition{};
        std::uint64_t token{}, projectionRevision{};
        bool scheduled{}, inFlight{}, ready{};
        ServiceClass service{ServiceClass::ordinary};
        ServiceOrder<ActorId>::Position readyPosition;
        Clock::time_point retryAfter{Clock::time_point::min()};
        Due::iterator due;
        std::unique_ptr<DeferredResult> result;
    };
    explicit Impl(DeferredOptions value) : options(value), paused(value.calculationPaused) {
        if (!options.maxActors || options.maxActors > maxOrdinaryActors || !options.maxEvents || options.maxEvents > maxEvents ||
            !options.maxEventsPerActor || options.maxEventsPerActor > 1024 || !options.batchEvents || options.batchEvents > 1024) throw std::invalid_argument("invalid deferred limits");
        batch.resize(options.batchEvents);
        worker = std::jthread([this](std::stop_token stop) { run(stop); });
    }
    ~Impl() {
        { std::scoped_lock lock(mutex); worker.request_stop(); }
        cv.notify_all();
    }
    std::size_t actorSlots() const { return options.maxActors + static_cast<std::size_t>(options.reservePlayer); }
    std::size_t chargedActors() const {
        return actors.size() - static_cast<std::size_t>(options.reservePlayer && actors.contains(playerActorId));
    }
    std::size_t movementReserve() const {
        return options.reserveMovement ? std::min(actorSlots(), options.maxEvents - 1) : 0;
    }
    std::size_t ordinaryEventLimit() const { return options.maxEvents - movementReserve(); }
    std::size_t ordinaryActorLimit() const {
        return options.maxEventsPerActor - static_cast<std::size_t>(movementReserve() && options.maxEventsPerActor > 1);
    }
    std::size_t ordinaryBudget() const { return payloadBudget - (actorSlots() * 3 + movementReserve()) * chargedBytes; }
    bool schedule(ActorId id, Record& actor, std::chrono::milliseconds delay) {
        const auto when = std::max(actor.retryAfter, Clock::now() + std::max(delay, std::chrono::milliseconds{0}));
        if (actor.scheduled) {
            if (actor.due->first <= when) return true;
            auto node = due.extract(actor.due);
            node.key() = when;
            actor.due = due.insert(std::move(node));
        } else {
            try { actor.due = due.emplace(when, id); }
            catch (const std::bad_alloc&) { return reject(); }
            actor.scheduled = true;
        }
        cv.notify_all(); return true;
    }
    void requeue(Record& actor, Due::node_type node, Clock::time_point when) {
        if (actor.scheduled && actor.due->first >= actor.retryAfter && actor.due->first <= when) return;
        if (actor.scheduled) due.erase(actor.due);
        node.key() = when;
        actor.due = due.insert(std::move(node));
        actor.scheduled = true;
    }
    void discardReady(Record& actor) noexcept {
        if (actor.ready) {
            ready.erase(actor.readyPosition, actor.service);
            actor.ready = false;
        }
        actor.result.reset();
    }
    void acceptSelection(Record& actor, bool active) noexcept {
        auto& saved = actor.checkpoint;
        saved.admissionActive = active;
        actor.selectionSequence = saved.committedSequence + saved.pending.size() + saved.pendingPause.has_value();
        discardReady(actor);
    }
    bool admit(ActorId id, Record& actor, const DeferredCommand& c, std::chrono::milliseconds delay,
        bool movement = false) {
        const bool boundary = control(c);
        const auto limit = boundary ? options.maxEvents + actorSlots() * 2 :
            movement ? options.maxEvents : ordinaryEventLimit();
        const auto actorLimit = boundary ? options.maxEventsPerActor + 2 :
            movement ? options.maxEventsPerActor : ordinaryActorLimit();
        const auto budget = boundary ? payloadBudget - actorSlots() * chargedBytes :
            movement ? payloadBudget - actorSlots() * 3 * chargedBytes : ordinaryBudget();
        const auto day = tailDay(actor.checkpoint);
        if (actor.checkpoint.pendingPause) return reject();
        bool selection = actor.checkpoint.admissionActive;
        if (c.kind == CommandKind::resume) { if (selection) return reject(); selection = true; }
        else { if (!selection) return reject(); if (c.kind == CommandKind::pause) selection = false; }
        if (!fitsInterval(c, day, id) || actor.checkpoint.pending.size() >= actorLimit || pending >= limit ||
            (chargedActors() + pending + 1) * chargedBytes > budget ||
            actor.checkpoint.pending.size() >= std::numeric_limits<std::uint64_t>::max() - actor.checkpoint.committedSequence) return reject();
        // Prepare every allocation before committing an ordinary receipt. In
        // particular, a first/earlier due-node allocation cannot throw after the
        // command has entered pending and cause its caller to replay it.
        static_assert(std::is_nothrow_copy_constructible_v<DeferredCommand>);
        auto& events = actor.checkpoint.pending;
        try {
            if (events.size() == events.capacity()) events.reserve(std::max(events.size() + 1, events.capacity() * 2));
        } catch (const std::bad_alloc&) { return reject(); }
        if (!schedule(id, actor, delay)) return false;
        events.push_back(c); ++pending;
        if (boundary) acceptSelection(actor, selection);
        return true;
    }
    bool reject() { ++rejected; return false; }
    void run(std::stop_token stop);
    DeferredOptions options;
    mutable std::mutex mutex;
    std::condition_variable cv;
    std::unordered_map<ActorId, Record> actors;
    Due due;
    ServiceOrder<ActorId> ready;
    std::vector<DeferredCommand> batch; // reserved before the worker starts, owned by that worker
    std::size_t pending{}, inFlight{};
    std::uint64_t generation{}, incarnation{}, commands{}, jobs{}, rejected{}, stale{}, workerFailures{};
    bool paused{}, lowPriority{};
    double computeMilliseconds{};
    std::jthread worker; // destroyed FIRST: joins before mutex/cv/registry lifetime ends
};
} // namespace lp
