#include "adapters/skyrim/TravelCapture.hpp"
#include "mcm/MenuChoices.hpp"
#include "serialization/State.hpp"
#include "simulation/Simulation.hpp"
#include "support/Checks.hpp"
#include <cmath>
#include <iostream>
#include <limits>

void journeyQueueTests();

namespace {
using namespace lp;
using lp::test::check;
constexpr Activity walk{{0, 0, 0, 0.1, 0, 0.5}, 0.001, 0.0001};
constexpr auto legs = static_cast<std::size_t>(Region::legs);
constexpr auto core = static_cast<std::size_t>(Region::core);
void near(double a, double b) {
    check(std::isfinite(a) && std::abs(a - b) < 2e-12, "Unexpected travel result");
}

void inactivity() {
    auto start = initialState(10);
    start.regions[0].condition = 0.9;
    const auto before = simulate(start, 10.75, {}, {}, {}, {});
    for (const auto rate : travelRates) {
        // One quarter of a grace day remains before this two-day ride.
        const auto ride = simulate(before, 12.75, {}, {}, {}, {}, FastTravel{2, {rate, false}, walk});
        const double charged = 2 * rate / 100.0;
        near(ride.regions[0].condition, simulate(start, 10.75 + charged, {}, {}, {}, {}).regions[0].condition);
        near(ride.regions[0].lastActiveDay, 12 - charged);
        near(ride.regions[legs].dailyLoad, 0);
        check(ride.quotaDay == 12 && ride.day == 12.75, "Travel discount changed the calendar");
        const auto later = simulate(ride, 13.75, {}, {}, {}, {});
        near(later.regions[0].condition, simulate(start, 11.75 + charged, {}, {}, {}, {}).regions[0].condition);
        if (rate == 100) check(encode(ride) == encode(simulate(before, 12.75, {}, {}, {}, {})),
            "Full inactivity on horseback differs from ordinary time");
    }
    // A previous unobserved interval is charged in full, even at zero percent.
    const auto delayed = simulate(start, 15, {}, {}, {}, {}, FastTravel{2, {0, false}, walk});
    near(delayed.regions[0].condition, simulate(start, 13, {}, {}, {}, {}).regions[0].condition);
    for (const auto& bad : {FastTravel{0}, FastTravel{-1}, FastTravel{2}, FastTravel{1, {75, true}, walk}}) {
        bool refused{};
        try { (void)simulate(start, 11, {}, {}, {}, {}, bad); }
        catch (const std::invalid_argument&) { refused = true; }
        check(refused, "Invalid travel duration or rate accepted");
    }
}

void walking() {
    auto start = initialState(1);
    start.regions[legs].dailyLoad = 0.98;
    const auto foot = simulate(start, 1.5, {}, {}, {}, {}, FastTravel{0.5, {25, true}, walk});
    near(foot.regions[legs].dailyLoad, 1);
    near(foot.regions[core].dailyLoad, 0.012);
    near(foot.regions[0].dailyLoad, 0);
    const auto next = simulate(foot, 2, {}, {}, {}, {}, FastTravel{0.5, {25, true}, walk});
    near(next.regions[legs].dailyLoad, 0.06);
    near(next.regions[legs].lastActiveDay, 2);
    const auto longTrip = simulate(next, 302, {}, {}, {}, {}, FastTravel{300, {0, true}, walk});
    near(longTrip.regions[legs].dailyLoad, 0.18);
    near(longTrip.regions[core].dailyLoad, 0.036);
    near(longTrip.regions[0].condition, next.regions[0].condition);
    for (auto mode : {NutritionMode::off, NutritionMode::standalone, NutritionMode::survival}) {
        constexpr SurvivalSample hungry{true, true, 1};
        const auto ordinary = simulate(start, 4, {}, {mode}, hungry, hungry);
        for (const auto rate : travelRates) {
            StepEffects effects;
            const auto trip = simulate(start, 4, {}, {mode}, hungry, hungry, FastTravel{3, {rate, true}, walk}, &effects);
            const auto ride = simulate(start, 4, {}, {mode}, hungry, hungry, FastTravel{3, {rate, false}, walk});
            near(trip.nutrition.day, ordinary.nutrition.day);
            near(trip.nutrition.reserve, ordinary.nutrition.reserve);
            near(trip.nutrition.reserve, ride.nutrition.reserve);
            near(effects.energyPortions, 0);
            near(trip.regions[0].condition, ride.regions[0].condition);
            if (mode == NutritionMode::off)
                check(trip.regions[legs].condition > ride.regions[legs].condition, "Walking did not help legs");
        }
    }
    start.nutrition.reserve = -1;
    const auto depleted = simulate(start, 2, {}, {NutritionMode::standalone}, {}, {}, FastTravel{1, {0, true}, walk});
    near(depleted.regions[legs].condition, depleted.regions[0].condition);
}

void capture() {
    TravelCapture trip;
    trip.nativeEnd(24);
    check(!trip.pending(), "Travel without a departure");
    trip.observe(3, false);
    trip.positionStart(false, false);
    trip.positionEnd();
    for (double invalid : {0.0, -1.0, std::numeric_limits<double>::infinity(), std::nan("")}) trip.nativeEnd(invalid);
    check(!trip.pending() && !trip.arrival(7, 3, false), "Teleport or malformed travel awarded exercise");
    trip.nativeEnd(12);
    trip.nativeEnd(36);
    trip.observe(4, true);
    check(!trip.arrival(3, 3, false) && !trip.arrival(4, 4, false), "Double charge at an advanced tail");
    const auto onFoot = trip.arrival(4, 3, false);
    check(onFoot && onFoot->onFoot && onFoot->days == 0.5, "Duplicate native end overwrote the first trip");
    near(trip.arrival(4, 3.75, false).value().days, 0.25);
    check(!trip.arrival(4, 3, true).value().onFoot, "Mounted arrival trained legs");
    for (const bool vr : {true, false}) {
        for (const bool mountedAtStart : {true, false}) {
            trip = {};
            trip.observe(4, mountedAtStart);
            trip.positionStart(vr, !mountedAtStart);
            trip.positionEnd();
            if (!vr) trip.nativeEnd(3);
            const auto ride = trip.arrival(4.125, 4, false);
            check(ride && !ride->onFoot && ride->days == 0.125, "Automatic dismount earned walking");
        }
    }
}

void menu() {
    auto file = std::make_shared<Configuration>();
    file->settings.travelInactivityPercent = 50;
    MenuChoices menu;
    menu.scope = ActorScope::party;
    menu.nutrition.choose(NutritionMode::standalone);
    for (const auto value : travelRates) {
        menu.travel.reset();
        check(readTravelSelection(menu.travel, 1, std::array{value}), "Valid LPFT rejected");
        check(!readTravelSelection(menu.travel, 1, std::array{value}), "Duplicate LPFT accepted");
        const auto active = menu.resolve(file, file);
        check(active->settings.travelInactivityPercent == value, "Travel override lost");
        menu.travel.reset();
        const auto reset = menu.resolve(active, file);
        check(reset->settings.travelInactivityPercent == 50 && reset->settings.actors.companions &&
            reset->settings.nutrition.mode == NutritionMode::standalone, "Reset overwrote other settings");
    }
    check(!readTravelSelection(menu.travel, 1, {}) && !readTravelSelection(menu.travel, 2, std::array<std::uint8_t,1>{25}) &&
        !readTravelSelection(menu.travel, 1, std::array<std::uint8_t,1>{26}) && !menu.travel, "Bad LPFT accepted");
}
}

int main() {
    try {
        inactivity(); walking(); capture(); menu(); journeyQueueTests();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
