#include "mcm/ConditionPage.hpp"
#include "support/Checks.hpp"

int main() {
    using namespace lp;
    using lp::test::check;
    ConditionReport report{initialState(10), {}, true, {}};
    report.history.observe(report.state);
    auto page = describeCondition(report, {}, {});
    check(page.size() == 33 && page[3] == "+0.0 / --" && page[5] == "--", "unknown history");
    report.state = advance(report.state, 11, {}, 0.75);
    report.history.observe(report.state);
    page = describeCondition(report, {}, {});
    check(page[3] == "+0.0 / +0.0" && page[5] == "--" && page[6] == "18.0 h", "grace vs training");
    report.history.exercise(11, 1, Activity{{1}});
    report.state.regions[0].dailyLoad = 1;
    report.state.regions[0].condition = -0.25;
    page = describeCondition(report, {}, {});
    check(page[3] == "-25.0 / -25.0" && page[5] == "0.0 h ago" && page[7] == "Daily cap", "arm");
    check(page[10] == "--" && page[12] == "Ready", "other region");
    check(!report.history.previous(30), "no sampling across gaps");
    report.state.nutrition.reserve = -1;
    page = describeCondition(report, {}, NutritionRules{NutritionMode::standalone});
    check(page[2] == "0%" && page[12] == "No energy", "deficit");
    report.active = false;
    check(describeCondition(report, {}, {}).front() == "Paused", "scope");
}
