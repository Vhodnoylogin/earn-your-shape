#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

namespace worker_fault {
using Clock = std::chrono::steady_clock;
inline std::thread::id mainThread;
inline std::atomic<bool> enabled{}, hold{}, entered{};
inline std::atomic<bool> recordSizes{}, novelSizesOnly{}, mainOnly{};
inline std::array<std::size_t, 128> knownSizes{};
inline std::atomic<std::size_t> knownCount{};
inline std::atomic<std::uint64_t> failures{};
inline std::atomic<std::size_t> permitted{};
inline std::atomic<std::int64_t> firstFailure{}, secondFailure{};

struct Scope {
    explicit Scope(bool gated = false, bool novel = false, bool main = false, std::size_t allowance = 0) {
        failures = 0; firstFailure = 0; secondFailure = 0; entered = false;
        hold = gated; novelSizesOnly = novel; mainOnly = main; permitted = allowance;
        enabled.store(true, std::memory_order_release);
    }
    ~Scope() { release(); }
    void release() noexcept {
        enabled.store(false, std::memory_order_release);
        hold.store(false, std::memory_order_release);
    }
};
} // namespace worker_fault
