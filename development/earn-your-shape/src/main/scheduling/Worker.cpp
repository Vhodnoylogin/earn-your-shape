#include "scheduling/DeferredImpl.hpp"
#include "simulation/Simulation.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif
namespace lp {
namespace {
struct Physiology {
    State state;
    std::optional<SurvivalSample> observation;
    bool active;
    double pauseDay;
};
// Advances the physiological checkpoint using the original event times and the
// observation held during each interval. No wall clock enters these formulas.
void apply(Physiology& actor, const DeferredCommand& c) {
    if (c.kind == CommandKind::resume) {
        const auto gap = c.day - actor.pauseDay;
        auto& state = actor.state;
        state.day = c.day;
        state.quotaDay = static_cast<std::int64_t>(std::floor(c.day));
        state.nutrition.day = std::min(c.day, state.nutrition.day + gap);
        for (auto& region : state.regions) region.lastActiveDay = std::min(c.day, region.lastActiveDay + gap);
        actor.active = true;
        actor.observation = c.sample;
        return;
    }
    Action action;
    if (c.kind == CommandKind::activity) action = Exercise{c.activity, c.units};
    if (c.kind == CommandKind::food) action = Meal{c.units};
    if (c.kind == CommandKind::fastTravel) action = FastTravel{c.units, c.travel, c.activity};
    actor.state = simulate(actor.state, c.day, c.rules, c.nutrition,
        actor.observation.value_or(c.sample), c.sample, action);
    actor.observation = c.sample;
    if (c.kind == CommandKind::pause) { actor.active = false; actor.pauseDay = c.day; actor.observation.reset(); }
}
} // namespace
void Deferred::Impl::run(std::stop_token stop) {
#ifdef _WIN32
    const bool priority = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL) != 0;
#else
    const bool priority = false;
#endif
    std::unique_lock lock(mutex); lowPriority = priority;
    auto workerRetryAfter = Clock::time_point::min();
    while (!stop.stop_requested()) {
        if (due.empty()) { cv.wait(lock); continue; }
        const auto now = Clock::now();
        const auto deadline = std::max(due.begin()->first, workerRetryAfter);
        if (deadline > now) {
            cv.wait_until(lock, deadline); continue;
        }
        auto dueNode = due.extract(due.begin());
        const auto id = dueNode.mapped();
        auto found = actors.find(id); if (found == actors.end()) continue;
        auto& actor = found->second;
        actor.scheduled = false;
        if (actor.retryAfter > now) {
            requeue(actor, std::move(dueNode), actor.retryAfter);
            continue;
        }
        actor.inFlight = true; inFlight = 1;
        const auto jobGeneration = generation, jobIncarnation = actor.incarnation, revision = actor.revision;
        const auto projectionRevision = actor.projectionRevision, token = actor.token;
        const auto& saved = actor.checkpoint;
        Physiology candidate{saved.state, saved.observation, saved.active, saved.pauseDay};
        std::optional<ConditionHistory> history;
        if (actor.history) history.emplace(*actor.history);
        const auto count = std::min(saved.pending.size(), options.batchEvents);
        static_assert(std::is_nothrow_copy_assignable_v<DeferredCommand> && std::is_nothrow_move_assignable_v<DeferredCommand>);
        std::copy_n(saved.pending.begin(), count, batch.begin());
        const bool foldPause = count == saved.pending.size() && count < options.batchEvents && saved.pendingPause.has_value();
        if (foldPause) batch[count] = *saved.pendingPause;
        const auto consumed = count + static_cast<std::size_t>(foldPause);
        const auto committedSequence = saved.committedSequence + consumed;
        const auto profile = saved.admissionActive && committedSequence >= actor.selectionSequence ? actor.profile : nullptr;
        const auto nutrition = actor.includeNutrition;
        cv.notify_all();
        // A load hint may gate numerical work without holding the mutex.
        // Tests also use this to deterministically retain an in-flight prefix.
        cv.wait(lock, [&] { return stop.stop_requested() || !paused; });
        if (stop.stop_requested()) break;
        lock.unlock();
        const auto begin = Clock::now();
        std::unique_ptr<DeferredResult> prepared;
        bool success = true;
        try {
            for (const auto& command : std::span{batch}.first(consumed)) {
                apply(candidate, command);
                if (!history) continue;
                if (command.kind == CommandKind::activity ||
                    (command.kind == CommandKind::fastTravel && command.travel.onFoot))
                    history->exercise(command.day, command.units, command.activity);
                history->observe(candidate.state);
            }
            if (candidate.active && profile) {
                prepared = std::make_unique<DeferredResult>();
                prepared->id = id; prepared->incarnation = jobIncarnation;
                prepared->revision = revision + 1; prepared->token = token;
                prepared->profile = profile;
                prepared->morphs = evaluate(candidate.state, *profile->projection, nutrition);
            }
        } catch (...) { success = false; }
        const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
        lock.lock(); inFlight = 0; computeMilliseconds += elapsed; ++jobs;
        found = actors.find(id);
        if (jobGeneration != generation || found == actors.end() || found->second.incarnation != jobIncarnation || found->second.revision != revision) { ++stale; cv.notify_all(); continue; }
        auto& current = found->second; current.inFlight = false;
        // Selection may have changed while calculating. Always fold the
        // history in order, but only publish through the latest cutoff.
        const bool publish = prepared && current.checkpoint.admissionActive &&
            committedSequence >= current.selectionSequence && current.projectionRevision == projectionRevision;
        if (success && publish && !current.ready) {
            // This is the last allocation before committing the prefix.
            try { current.readyPosition = ready.push(id, current.service); }
            catch (const std::bad_alloc&) { success = false; }
        }
        if (!success) {
            ++workerFailures;
            // Keep both the commands and the extracted schedule node. A
            // common gate also throttles failures across many due actors.
            workerRetryAfter = Clock::now() + std::chrono::milliseconds{100};
            current.retryAfter = workerRetryAfter;
            requeue(current, std::move(dueNode), current.retryAfter);
            cv.notify_all(); continue;
        }
        current.retryAfter = Clock::time_point::min();
        if (current.history && history) *current.history = *history;
        current.checkpoint.state = candidate.state; current.checkpoint.observation = candidate.observation;
        current.checkpoint.active = candidate.active; current.checkpoint.pauseDay = candidate.pauseDay;
        current.checkpoint.committedSequence = committedSequence;
        current.checkpoint.pending.erase(current.checkpoint.pending.begin(), current.checkpoint.pending.begin() + static_cast<std::ptrdiff_t>(count));
        if (foldPause) current.checkpoint.pendingPause.reset();
        pending -= consumed; commands += consumed; ++current.revision;
        if (publish) {
            current.result = std::move(prepared);
            current.ready = true;
        }
        if (!current.checkpoint.pending.empty() || current.checkpoint.pendingPause || current.projectionRevision != projectionRevision)
            requeue(current, std::move(dueNode), Clock::now());
        cv.notify_all();
    }
    inFlight = 0; cv.notify_all();
}
} // namespace lp
