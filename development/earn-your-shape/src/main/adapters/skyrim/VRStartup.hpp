#pragma once
#include <atomic>
#include <cstdint>
#include <string_view>

namespace lp {
// On SKSEVR the first NEW can enter gameplay without a kNewGame message.
// Only a complete transition out of the initial menu can arm this path.
// The event sink never reads the world or takes the simulation lock.
class VRStartup {
public:
    struct Scene {
        std::uintptr_t world{}, playerRoot{};
        std::uint32_t cell{};
        bool operator==(const Scene&) const = default;
    };

    void menu(std::string_view name, bool opening) noexcept {
        auto from = phase.load();
        if (from == Phase::done) return;
        auto to = from;
        if (name == "Main Menu") {
            if (opening) to = from == Phase::waiting || from == Phase::main ? Phase::main : Phase::done;
            else if (from == Phase::main) to = Phase::left;
        } else if (name == "Loading Menu") {
            if (opening && from == Phase::left) to = Phase::loading;
            else if (!opening && from == Phase::loading) to = Phase::verify;
            else if (opening && from == Phase::verify) to = Phase::done;
        }
        if (from != to) phase.compare_exchange_strong(from, to);
    }

    void cancel() noexcept { phase.store(Phase::done); }
    bool pending() const noexcept { return phase.load() == Phase::verify; }

    // Only the main task writes previous. A blocked or changed scene starts
    // the observation over. A load/reset always wins over the fallback.
    bool consume(Scene current) noexcept {
        if (!pending()) return false;
        const bool stable = current.world && current.playerRoot && current.cell && current == previous;
        previous = current;
        auto expected = Phase::verify;
        return stable && phase.compare_exchange_strong(expected, Phase::done);
    }

private:
    enum class Phase { waiting, main, left, loading, verify, done };
    std::atomic<Phase> phase{Phase::waiting};
    Scene previous{};
};
} // namespace lp
