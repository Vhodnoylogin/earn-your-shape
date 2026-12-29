#include "fitness/Training.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
using namespace lp;

void check(bool condition, const char* reason)
{
    if (!condition) throw std::runtime_error(reason);
}

void dailyQuota()
{
    const Rules rules{};
    TrainingState progress{};
    const auto& regions = progress.regions;
    const Regions load{1, 0, 0, 0, 0, 0.25};
    fitness::applyLoad(progress, 0.5, 2, load, rules, 1);
    const double first = regions.front().condition;
    check(first > 0 && regions.back().dailyLoad == 0.5, "independent quotas");
    check(regions[1].condition == 0 && regions[1].lastActiveDay == 0, "inactive muscle changed");
    fitness::applyLoad(progress, 0.8, std::numeric_limits<double>::max(), load, rules, 1);
    check(regions.front().condition == first && regions.front().lastActiveDay == 0.8,
        "capped work must renew the grace period");
    check(regions.back().dailyLoad == rules.dailyLimit, "large load not bounded");
    fitness::advanceRegions(progress, 0.8, 1.0, true, rules);
    check(regions.front().condition == first && regions.front().dailyLoad == 0, "midnight");
    fitness::applyLoad(progress, 1.0, 1, load, rules, 0);
    check(regions.front().condition == first && regions.front().dailyLoad == rules.dailyLimit,
        "training with no gain must still consume quota");
    fitness::applyDeficit(progress, 0.4, rules);
    check(regions.front().condition < first, "missing deficit effect during grace");
    const double after = regions.front().condition;
    fitness::advanceRegions(progress, 1, 2, true, rules);
    check(regions.front().condition == after, "decay started during grace");
    fitness::advanceRegions(progress, 2, 3, true, rules);
    check(regions.front().condition < after && fitness::validRegions(progress, 3), "no decay");
}

void invalidLoad()
{
    TrainingState progress{};
    const auto& regions = progress.regions;
    try {
        fitness::applyLoad(progress, 0, 1, Regions{1, 1, 0, 0, 1, -1}, Rules{}, 1);
        throw std::runtime_error("negative load accepted");
    } catch (const std::invalid_argument&) {}
    for (const auto& region : regions)
        check(region.condition == 0 && region.dailyLoad == 0, "partly applied invalid load");
}
} // namespace

int main()
{
    dailyQuota();
    invalidLoad();
}
