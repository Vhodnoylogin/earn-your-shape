#include "model/CoreCases.hpp"

namespace lp::test::core {
void initialStateAndClockBounds()
{
    const auto state = lp::initialState(10.75);
    check(lp::valid(state), "fresh state invalid");
    near(state.day, 10.75);
    check(state.quotaDay == 10, "initial quota day not floored");
    for (const auto& region : state.regions) {
        near(region.condition, 0);
        near(region.dailyLoad, 0);
        near(region.lastActiveDay, 10.75);
    }
    for (const double invalidDay : {-1.0, nan, infinity, -infinity, 9223372036854775808.0}) {
        rejects([&] { (void)lp::initialState(invalidDay); });
    }
    const auto large = lp::initialState(std::nextafter(9223372036854775808.0, 0.0));
    check(lp::valid(large), "largest representable safe quota day rejected");
    check(large.quotaDay >= 0, "large quota day overflowed");
}

void rulesValidation()
{
    check(lp::valid(lp::Rules{}), "default rules invalid");
    auto rules = lp::Rules{};
    rules.gain[2] = -0.1;
    check(!lp::valid(rules), "negative gain accepted");
    rules = lp::Rules{};
    rules.decay[4] = nan;
    check(!lp::valid(rules), "NaN decay accepted");
    rules = lp::Rules{};
    rules.graceDays = infinity;
    check(!lp::valid(rules), "infinite grace accepted");
    rules = lp::Rules{};
    rules.dailyLimit = -1;
    check(!lp::valid(rules), "negative cap accepted");
    rules.gain.fill(0);
    rules.decay.fill(0);
    rules.graceDays = 0;
    rules.dailyLimit = 0;
    check(lp::valid(rules), "valid zero rules rejected");
}

void stateValidation()
{
    const auto baseline = lp::initialState(5.25);
    auto state = baseline;
    state.day = nan;
    check(!lp::valid(state), "NaN state day accepted");
    state = baseline;
    state.quotaDay = 4;
    check(!lp::valid(state), "mismatched quota accepted");
    for (const double condition : {-1.001, 1.001, nan, infinity}) {
        state = baseline;
        state.regions[0].condition = condition;
        check(!lp::valid(state), "invalid condition accepted");
    }
    for (const double activeDay : {-1.0, 5.5, nan, infinity}) {
        state = baseline;
        state.regions[5].lastActiveDay = activeDay;
        check(!lp::valid(state), "invalid activity day accepted");
    }
    for (const double load : {-0.1, nan, infinity}) {
        state = baseline;
        state.regions[3].dailyLoad = load;
        check(!lp::valid(state), "invalid daily load accepted");
    }
    state = baseline;
    state.regions[0].condition = -1;
    state.regions[1].condition = 1;
    state.regions[2].dailyLoad = std::numeric_limits<double>::max();
    check(lp::valid(state), "finite state boundaries rejected");
}

void graceAndDeclineBelowInitial()
{
    lp::Rules rules;
    rules.decay.fill(0.5);
    rules.graceDays = 2;
    const auto initial = lp::initialState(4.25);
    const auto duringGrace = lp::advance(initial, 6.25, rules);
    for (const auto& region : duringGrace.regions) {
        near(region.condition, 0);
    }
    const auto afterGrace = lp::advance(initial, 7.25, rules);
    near(afterGrace.regions[0].condition, -1 + std::exp(-0.5));
    check(afterGrace.regions[0].condition < 0, "inactivity never fell below initial appearance");
    const auto farFuture = lp::advance(initial, 100000, rules);
    near(farFuture.regions[5].condition, -1);
    check(lp::valid(farFuture), "long absence invalidated state");
}

void exactGraceOverlapAndPartitionInvariance()
{
    lp::Rules rules;
    rules.graceDays = 1.25;
    rules.decay = {0.02, 0.1, 0.3, 0.5, 1.0, 2.0};
    auto initial = lp::initialState(3.5);
    for (std::size_t i = 0; i < lp::regionCount; ++i) {
        initial.regions[i].condition = -0.5 + static_cast<double>(i) * 0.25;
    }
    const auto whole = lp::advance(initial, 9.0, rules);
    auto partitioned = initial;
    for (const double day : {3.6, 4.0, 4.75, 4.8, 5.0, 6.25, 7.0, 9.0}) {
        partitioned = lp::advance(partitioned, day, rules);
    }
    for (std::size_t i = 0; i < lp::regionCount; ++i) {
        const double expected = -1 + (initial.regions[i].condition + 1) *
                                         std::exp(-rules.decay[i] * (9.0 - 4.75));
        near(whole.regions[i].condition, expected);
        near(partitioned.regions[i].condition, expected);
        near(partitioned.regions[i].lastActiveDay, initial.regions[i].lastActiveDay);
    }
}

void trainingGainAndRegionalIsolation()
{
    auto rules = noDecay();
    rules.gain.fill(0.8);
    rules.dailyLimit = 10;
    auto initial = lp::initialState(2.0);
    initial.regions[0].condition = -0.5;
    const auto trained = lp::train(initial, 2.25, 2.0, lp::Regions{0.25, 0, 0, 0, 0, 0}, rules);
    near(trained.regions[0].condition, 1 - 1.5 * std::exp(-0.8 * 0.5));
    near(trained.regions[0].dailyLoad, 0.5);
    near(trained.regions[0].lastActiveDay, 2.25);
    for (std::size_t i = 1; i < lp::regionCount; ++i) {
        near(trained.regions[i].condition, 0);
        near(trained.regions[i].dailyLoad, 0);
        near(trained.regions[i].lastActiveDay, 2.0);
    }
    check(same(initial, lp::train(initial, 2.0, 0, allRegions, rules)),
          "zero activity changed state");
}

void trainingAdvancesBeforeApplyingGain()
{
    lp::Rules rules;
    rules.gain.fill(0.8);
    rules.decay.fill(0.5);
    rules.graceDays = 0;
    const auto initial = lp::initialState(0);
    const auto trained = lp::train(initial, 2, 0.5, armsOnly, rules);
    const double decayed = -1 + std::exp(-1.0);
    near(trained.regions[0].condition, 1 - (1 - decayed) * std::exp(-0.4));
    near(trained.regions[1].condition, decayed);
    near(trained.regions[0].lastActiveDay, 2);
    near(trained.regions[1].lastActiveDay, 0);
}

void dailyCapsAndCalendarReset()
{
    auto rules = noDecay();
    rules.gain.fill(1);
    rules.dailyLimit = 1;
    auto state = lp::train(lp::initialState(10.1), 10.2, 0.75,
                           lp::Regions{1, 0.5, 0, 0, 0, 0}, rules);
    near(state.regions[0].dailyLoad, 0.75);
    near(state.regions[1].dailyLoad, 0.375);
    state = lp::train(state, 10.3, 1, lp::Regions{1, 0.5, 0, 0, 0, 0}, rules);
    near(state.regions[0].dailyLoad, 1);
    near(state.regions[0].condition, 1 - std::exp(-1.0));
    near(state.regions[1].dailyLoad, 0.875);
    const auto capped = lp::train(state, 10.9, 100, armsOnly, rules);
    near(capped.regions[0].condition, state.regions[0].condition);
    near(capped.regions[0].lastActiveDay, 10.9);
    near(capped.regions[1].lastActiveDay, 10.3);
    const auto reset = lp::advance(capped, 11, rules);
    for (const auto& region : reset.regions) {
        near(region.dailyLoad, 0);
    }
    near(reset.regions[0].condition, capped.regions[0].condition);
    const auto nextDay = lp::train(capped, 11.0, 0.25, armsOnly, rules);
    near(nextDay.regions[0].dailyLoad, 0.25);
    near(nextDay.regions[0].condition, 1 - std::exp(-1.25));
    check(nextDay.quotaDay == 11, "calendar cap reset failed");
}

void cappedActivityRefreshesGrace()
{
    lp::Rules rules;
    rules.gain.fill(0);
    rules.decay.fill(0.5);
    rules.graceDays = 0.5;
    rules.dailyLimit = 0;
    const auto initial = lp::initialState(0);
    const auto active = lp::train(initial, 0.4, 1, armsOnly, rules);
    const auto later = lp::advance(active, 0.8, rules);
    near(later.regions[0].condition, 0);
    check(later.regions[1].condition < 0, "capped regional activity refreshed unrelated grace");
    near(active.regions[0].dailyLoad, 0);
}

void loweredCapsDoNotEraseConsumedLoad()
{
    auto rules = noDecay();
    rules.dailyLimit = 3;
    auto state = lp::train(lp::initialState(0), 0.1, 2, armsOnly, rules);
    rules.dailyLimit = 1;
    const auto after = lp::train(state, 0.2, 1, armsOnly, rules);
    near(after.regions[0].dailyLoad, 2);
    near(after.regions[0].condition, state.regions[0].condition);
    near(after.regions[0].lastActiveDay, 0.2);
}

void finiteExtremeActivityAndBounds()
{
    auto rules = noDecay();
    rules.gain.fill(std::numeric_limits<double>::max());
    const double huge = std::numeric_limits<double>::max();
    const auto trained = lp::train(lp::initialState(0), 0.25, huge,
                                   lp::Regions{huge, huge, huge, huge, huge, huge}, rules);
    for (const auto& region : trained.regions) {
        near(region.condition, 1);
        near(region.dailyLoad, 1);
    }
    rules.decay.fill(huge);
    rules.graceDays = 0;
    const auto decayed = lp::advance(trained, 3, rules);
    for (const auto& region : decayed.regions) {
        near(region.condition, -1);
    }
    check(lp::valid(decayed), "extreme finite activity escaped bounds");
    rules.graceDays = huge;
    near(lp::advance(lp::initialState(0), 100, rules).regions[0].condition, 0);
}

void trainingPartitionInvariance()
{
    auto rules = noDecay();
    rules.dailyLimit = 10;
    rules.gain = {0.1, 0.3, 0.7, 1, 1.3, 2};
    const auto initial = lp::initialState(1);
    const auto once = lp::train(initial, 1.5, 2.5, allRegions, rules);
    auto split = initial;
    for (int iteration = 0; iteration < 10; ++iteration) {
        split = lp::train(split, 1.5, 0.25, allRegions, rules);
    }
    for (std::size_t i = 0; i < lp::regionCount; ++i) {
        near(once.regions[i].condition, split.regions[i].condition);
        near(once.regions[i].dailyLoad, split.regions[i].dailyLoad);
    }
}

void rollbackNonfiniteAndInvalidInputAtomicity()
{
    const auto rules = lp::Rules{};
    const auto state = lp::initialState(10.5);
    const auto saved = lp::encode(state);
    for (const double day : {10.4, -1.0, nan, infinity, -infinity, 9223372036854775808.0}) {
        rejects([&] { (void)lp::advance(state, day, rules); });
        rejects([&] { (void)lp::train(state, day, 1, allRegions, rules); });
    }
    for (const double units : {-0.1, nan, infinity, -infinity}) {
        rejects([&] { (void)lp::train(state, 11, units, allRegions, rules); });
    }
    for (const double weight : {-0.1, nan, infinity, -infinity}) {
        auto weights = allRegions;
        weights[5] = weight;
        rejects([&] { (void)lp::train(state, 11, 1, weights, rules); });
    }
    auto badRules = rules;
    badRules.gain[5] = nan;
    rejects([&] { (void)lp::train(state, 11, 1, allRegions, badRules); });
    rejects([&] { (void)lp::advance(state, 11, badRules); });
    auto badState = state;
    badState.regions[5].lastActiveDay = 11;
    rejects([&] { (void)lp::advance(badState, 11, rules); });
    rejects([&] { (void)lp::train(badState, 11, 1, allRegions, rules); });
    rejects([&] { (void)lp::encode(badState); });
    check(lp::encode(state) == saved, "rejected operation changed source state");
}
} // namespace lp::test::core
