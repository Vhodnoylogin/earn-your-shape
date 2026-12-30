#include "morphs/Projection.hpp"
#include "Cases.hpp"
#include <nlohmann/json.hpp>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <Psapi.h>
#endif

namespace lp::test::deferred {
namespace {
double processCpuMilliseconds() {
#ifdef _WIN32
    FILETIME created{}, ended{}, kernel{}, user{};
    if (GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user)) {
        ULARGE_INTEGER k{}, u{}; k.LowPart = kernel.dwLowDateTime; k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime; u.HighPart = user.dwHighDateTime; return (k.QuadPart + u.QuadPart) / 10000.0;
    }
#endif
    return -1;
}
Json processMemory() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX memory{}; memory.cb = sizeof(memory);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
        return {{"workingSetBytes", memory.WorkingSetSize}, {"privateBytes", memory.PrivateUsage},
            {"processLifetimePeakWorkingSetBytes", memory.PeakWorkingSetSize}};
#endif
    return nullptr;
}
double percentile(std::vector<double> values, double quantile) { std::sort(values.begin(), values.end()); return values[static_cast<std::size_t>((values.size() - 1) * quantile)]; }
} // namespace

Json benchmark(const lp::Configuration& config) {
    Json reports = Json::array();
    for (const unsigned actors : {1u, 16u, 256u, 4096u}) {
        lp::Deferred queue({.reservePlayer = true});
        std::vector<std::shared_ptr<const lp::Profile>> profiles;
        for (const auto* name : {"himbo", "cbbe", "3ba", "bhunp"}) profiles.push_back(std::make_shared<const lp::Profile>(config.profiles.at(name)));
        for (std::uint32_t i = 1; i <= actors; ++i) check(queue.addActor(i, lp::initialState(0)), "benchmark register failed");
        std::vector<lp::State> expected(actors, lp::initialState(0)); std::vector<std::optional<lp::SurvivalSample>> observations(actors);
        std::vector<double> captureMicroseconds, admissionAttemptMicroseconds; std::size_t retries{};
        const auto wallBegin = Clock::now(); const auto cpuBegin = processCpuMilliseconds();
        const unsigned rounds = actors == 1 ? 4000 : actors == 16 ? 250 : 20;
        for (unsigned round = 0; round < rounds; ++round) for (std::uint32_t i = 1; i <= actors; ++i) {
            auto c = command((round + 1) * .1, round % 7 == 0 ? lp::CommandKind::food : lp::CommandKind::activity);
            const auto captured = Clock::now();
            while (true) {
                const auto attempt = Clock::now(); const bool accepted = queue.enqueue(i, c, 0ms);
                admissionAttemptMicroseconds.push_back(std::chrono::duration<double, std::micro>(Clock::now() - attempt).count());
                if (accepted) break;
                ++retries; check(Clock::now() - captured < 10s, "benchmark admission failed to drain"); std::this_thread::sleep_for(1ms);
            }
            captureMicroseconds.push_back(std::chrono::duration<double, std::micro>(Clock::now() - captured).count());
            reference(expected[i - 1], observations[i - 1], c);
            // Model bounded projection cadence, not one mesh update per event.
            if (round % 4 == 3 || round + 1 == rounds) queue.requestProjection(i, profiles[(i - 1) % 4], true, 1, 0ms);
        }
        check(queue.waitIdle(30s), "benchmark drain timed out");
        const auto elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - wallBegin).count();
        const auto cpuMs = processCpuMilliseconds() - cpuBegin;
        const auto stats = queue.stats();
        for (std::uint32_t i = 1; i <= actors; ++i) same(queue.state(i)->state, expected[i - 1]);
        const auto outputs = queue.takeResults(actors + 1); check(outputs.size() == actors, "benchmark results not coalesced per actor");
        for (const auto& output : outputs) check(output.morphs == lp::evaluate(expected[output.id - 1], *output.profile, true), "benchmark profile mismatch");
        const auto idleJobs = queue.stats().jobs; const auto idleCpuBegin = processCpuMilliseconds();
        std::this_thread::sleep_for(250ms);
        const auto idleCpuMs = processCpuMilliseconds() - idleCpuBegin; check(queue.stats().jobs == idleJobs, "benchmark idle jobs appeared");
        reports.push_back({{"workload", "zero-delay burst stress"}, {"delayMilliseconds", 0}, {"actors", actors}, {"commands", stats.commands}, {"jobs", stats.jobs}, {"elapsedMs", elapsedMs},
            {"processCpuMsIncludingSequentialReference", cpuMs}, {"workerComputeMs", stats.computeMilliseconds},
            {"captureMicroseconds", {{"p50", percentile(captureMicroseconds, .5)}, {"p95", percentile(captureMicroseconds, .95)},
                {"p99", percentile(captureMicroseconds, .99)}, {"max", *std::max_element(captureMicroseconds.begin(), captureMicroseconds.end())}}},
            {"individualAdmissionAttemptMicroseconds", {{"p50", percentile(admissionAttemptMicroseconds, .5)}, {"p95", percentile(admissionAttemptMicroseconds, .95)},
                {"p99", percentile(admissionAttemptMicroseconds, .99)}, {"max", *std::max_element(admissionAttemptMicroseconds.begin(), admissionAttemptMicroseconds.end())}}},
            {"admissionRetries", retries}, {"workerFailures", stats.workerFailures},
            {"belowNormalPriority", stats.lowPriority}, {"idle250msCpuMs", idleCpuMs},
            {"idleJobs", queue.stats().jobs - idleJobs}, {"sequentialStateBitExact", true}, {"fourProfileOutputsExact", true}});
    }
    // Nominal two-second debounce: receive a burst, save without waiting for the
    // worker, then verify the same admitted history after deferred integration.
    {
        constexpr std::uint32_t actors = 256; constexpr unsigned rounds = 20;
        lp::Deferred queue({.reservePlayer = true});
        std::vector<std::shared_ptr<const lp::Profile>> profiles;
        for (const auto* name : {"himbo", "cbbe", "3ba", "bhunp"}) profiles.push_back(std::make_shared<const lp::Profile>(config.profiles.at(name)));
        const auto memoryBefore = processMemory();
        for (std::uint32_t i = 1; i <= actors; ++i) check(queue.addActor(i, lp::initialState(0)), "deferred benchmark register failed");
        std::vector<lp::State> expected(actors, lp::initialState(0)); std::vector<std::optional<lp::SurvivalSample>> observations(actors);
        std::vector<double> admissions;
        const auto begin = Clock::now(); const auto cpuBegin = processCpuMilliseconds();
        for (unsigned round = 0; round < rounds; ++round) for (std::uint32_t i = 1; i <= actors; ++i) {
            const auto c = command((round + 1) * .1, round % 7 == 0 ? lp::CommandKind::food : lp::CommandKind::activity);
            const auto admission = Clock::now(); check(queue.enqueue(i, c, 2000ms), "nominal deferred admission unexpectedly full");
            admissions.push_back(std::chrono::duration<double, std::micro>(Clock::now() - admission).count());
            reference(expected[i - 1], observations[i - 1], c);
            if (round + 1 == rounds) check(queue.requestProjection(i, profiles[(i - 1) % 4], true, 2, 2000ms), "nominal projection failed");
        }
        const auto saveBegin = Clock::now(); const auto saved = queue.snapshot();
        const auto snapshotMs = std::chrono::duration<double, std::milli>(Clock::now() - saveBegin).count();
        const auto encodeBegin = Clock::now(); const auto bytes = lp::encodeDeferred(saved);
        const auto encodeMs = std::chrono::duration<double, std::milli>(Clock::now() - encodeBegin).count();
        const auto decodeBegin = Clock::now(); lp::DeferredCheckpoint decoded;
        check(lp::decodeDeferred(bytes, decoded), "nominal save decode failed");
        const auto decodeMs = std::chrono::duration<double, std::milli>(Clock::now() - decodeBegin).count();
        const auto memoryWithCheckpoint = processMemory();
        std::size_t savedPending{}; for (const auto& actor : saved.actors) savedPending += actor.pending.size() + static_cast<std::size_t>(actor.pendingPause.has_value());
        check(queue.waitIdle(10s), "nominal deferred drain timeout");
        for (std::uint32_t i = 1; i <= actors; ++i) same(queue.state(i)->state, expected[i - 1]);
        auto outputs = queue.takeResults(actors + 1); check(outputs.size() == actors, "nominal outputs not coalesced");
        for (const auto& output : outputs) check(output.morphs == lp::evaluate(expected[output.id - 1], *output.profile, true), "nominal profile mismatch");
        const auto stats = queue.stats();
        reports.push_back({{"workload", "nominal deferred burst with nonblocking save snapshot"}, {"delayMilliseconds", 2000},
            {"actors", actors}, {"commands", stats.commands}, {"jobs", stats.jobs}, {"elapsedMs", std::chrono::duration<double, std::milli>(Clock::now() - begin).count()},
            {"processCpuMsIncludingSequentialReferenceAndCodec", processCpuMilliseconds() - cpuBegin}, {"workerComputeMs", stats.computeMilliseconds},
            {"individualAdmissionAttemptMicroseconds", {{"p50", percentile(admissions, .5)}, {"p95", percentile(admissions, .95)}, {"p99", percentile(admissions, .99)}, {"max", *std::max_element(admissions.begin(), admissions.end())}}},
            {"checkpoint", {{"snapshotMs", snapshotMs}, {"encodeMs", encodeMs}, {"decodeMs", decodeMs}, {"bytes", bytes.size()}, {"savedPendingCommands", savedPending}}},
            {"memoryBeforeActors", memoryBefore}, {"memoryWithQueuedHistoryAndCheckpointCopies", memoryWithCheckpoint}, {"memoryAfterDrain", processMemory()},
            {"workerFailures", stats.workerFailures},
            {"belowNormalPriority", stats.lowPriority}, {"sequentialStateBitExact", true}, {"fourProfileOutputsExact", true}});
    }
    return {{"schema", 2}, {"pass", true}, {"scope", "Actual native Deferred worker and Core; no engine/SKEE/frame-time qualification. Process CPU includes sequential oracle/producer and has coarse Windows accounting. Capture includes retries only in burst-producer timing; individualAdmissionAttempt excludes sleeps. Worker compute is wall time inside pure batch. Memory is the whole test process, not per-actor or game memory."}, {"workloads", reports}};
}
} // namespace lp::test::deferred
