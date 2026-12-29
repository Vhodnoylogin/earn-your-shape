#include "living_physique/VRStartup.hpp"
#include <stdexcept>

namespace {
using Startup = lp::VRStartup;
constexpr Startup::Scene scene{10, 20, 30};

void require(bool ok) {
    if (!ok) throw std::runtime_error("Unexpected initial VR world decision");
}
void start(Startup& startup) {
    startup.menu("Main Menu", true);
    startup.menu("Main Menu", false);
    startup.menu("Loading Menu", true);
    startup.menu("Loading Menu", false);
}
} // namespace

int main() {
    Startup initial;
    // The playroom is loaded before the user selects NEW.
    initial.menu("Loading Menu", true);
    initial.menu("Loading Menu", false);
    require(!initial.pending() && !initial.consume(scene) && !initial.consume(scene));
    initial.menu("Main Menu", true);
    initial.menu("Loading Menu", true);
    initial.menu("Loading Menu", false);
    initial.menu("Main Menu", false);
    initial.menu("Loading Menu", false);
    require(!initial.pending());
    initial.menu("Loading Menu", true);
    require(!initial.pending());
    initial.menu("Loading Menu", false);
    require(initial.pending());
    for (auto incomplete : {Startup::Scene{}, {0, 20, 30}, {10, 0, 30}, {10, 20, 0}}) {
        require(!initial.consume(scene));
        require(!initial.consume(incomplete) && !initial.consume(incomplete));
    }
    require(!initial.consume(scene));
    require(!initial.consume({11, 20, 30}));
    require(!initial.consume({11, 21, 30}));
    require(!initial.consume({11, 21, 31}));
    require(!initial.consume(scene));
    require(initial.consume(scene));
    start(initial);
    require(!initial.pending() && !initial.consume(scene) && !initial.consume(scene));

    Startup loading;
    loading.cancel();
    start(loading);
    require(!loading.pending());
    for (int reason = 0; reason < 3; ++reason) {
        Startup interrupted;
        start(interrupted);
        require(!interrupted.consume(scene));
        if (reason == 0) interrupted.cancel(); // loading a save or authoritative SKSE event
        if (reason == 1) interrupted.menu("Main Menu", true);
        if (reason == 2) interrupted.menu("Loading Menu", true);
        require(!interrupted.consume(scene));
        start(interrupted);
        require(!interrupted.pending());
    }
}
