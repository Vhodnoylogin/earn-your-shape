#pragma once
#include "support/Checks.hpp"
#include "morphs/Projection.hpp"
#include "serialization/State.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace lp::test::core {
constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double nan = std::numeric_limits<double>::quiet_NaN();
constexpr lp::Regions armsOnly{1, 0, 0, 0, 0, 0};
constexpr lp::Regions allRegions{1, 1, 1, 1, 1, 1};

inline void near(double actual, double expected, double tolerance = 1e-12)
{
    if (!std::isfinite(actual) || !std::isfinite(expected) ||
        std::abs(actual - expected) > tolerance * std::max(1.0, std::abs(expected))) {
        throw std::runtime_error("numeric mismatch: " + std::to_string(actual) +
                                 " != " + std::to_string(expected));
    }
}

template <class Function>
void rejects(Function&& function)
{
    try {
        function();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("invalid input was not rejected with invalid_argument");
}

inline bool same(const lp::State& a, const lp::State& b)
{
    if (a.day != b.day || a.quotaDay != b.quotaDay ||
        a.nutrition.reserve != b.nutrition.reserve || a.nutrition.day != b.nutrition.day) {
        return false;
    }
    for (std::size_t i = 0; i < lp::regionCount; ++i) {
        if (a.regions[i].condition != b.regions[i].condition ||
            a.regions[i].lastActiveDay != b.regions[i].lastActiveDay ||
            a.regions[i].dailyLoad != b.regions[i].dailyLoad) {
            return false;
        }
    }
    return true;
}

inline lp::Rules noDecay()
{
    lp::Rules rules;
    rules.decay.fill(0.0);
    return rules;
}

inline lp::Profile exampleProfile()
{
    lp::MorphRule morph;
    morph.name = "Muscle";
    morph.below = {-0.8, 0.4, 0, 0, 0, 0};
    morph.above = {0.8, -0.4, 0, 0, 0, 0};
    return {"test", "Test profile", true, {morph}};
}

void initialStateAndClockBounds();
void rulesValidation();
void stateValidation();
void graceAndDeclineBelowInitial();
void exactGraceOverlapAndPartitionInvariance();
void trainingGainAndRegionalIsolation();
void trainingAdvancesBeforeApplyingGain();
void dailyCapsAndCalendarReset();
void cappedActivityRefreshesGrace();
void loweredCapsDoNotEraseConsumedLoad();
void finiteExtremeActivityAndBounds();
void trainingPartitionInvariance();
void rollbackNonfiniteAndInvalidInputAtomicity();
void morphSignsSumsClampsAndZeros();
void profileValidationAndUnsupported();
void morphExtremeFiniteCoefficients();
void morphProviderIdentityValidation();
void sharedProjectionBindingRegression();
void serializationRoundTripAndStableLayout();
void serializationRejectsTruncationTrailingAndCorruptionAtomically();
void serializationValidatesPayloadEvenWithValidChecksum();
void nutritionStandaloneAndDisabled();
void nutritionSurvivalAndIndependence();
void serializationLegacyNutritionMigration();
void exactMorphRemovalIgnoresUpdateThreshold();
} // namespace lp::test::core
