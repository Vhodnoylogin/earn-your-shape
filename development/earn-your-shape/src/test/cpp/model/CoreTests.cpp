#include "CoreCases.hpp"
#include <iostream>
#include <iterator>

int main()
{
    using namespace lp::test::core;
    struct Test {
        const char* name;
        void (*run)();
    };
    const Test tests[]{
        {"initial state and clock bounds", initialStateAndClockBounds},
        {"rules validation", rulesValidation},
        {"state validation", stateValidation},
        {"grace and decline below initial", graceAndDeclineBelowInitial},
        {"exact grace overlap and partition invariance", exactGraceOverlapAndPartitionInvariance},
        {"training gain and regional isolation", trainingGainAndRegionalIsolation},
        {"training advances before gain", trainingAdvancesBeforeApplyingGain},
        {"daily caps and calendar reset", dailyCapsAndCalendarReset},
        {"capped activity refreshes grace", cappedActivityRefreshesGrace},
        {"lowered caps preserve consumed load", loweredCapsDoNotEraseConsumedLoad},
        {"finite extreme activity and bounds", finiteExtremeActivityAndBounds},
        {"training partition invariance", trainingPartitionInvariance},
        {"invalid inputs and rollback atomicity", rollbackNonfiniteAndInvalidInputAtomicity},
        {"morph signs sums clamps and zeros", morphSignsSumsClampsAndZeros},
        {"profile validation and unsupported", profileValidationAndUnsupported},
        {"morph extreme finite coefficients", morphExtremeFiniteCoefficients},
        {"provider output-name identity", morphProviderIdentityValidation},
        {"shared projection named bindings and numeric preservation", sharedProjectionBindingRegression},
        {"serialization round trip and layout", serializationRoundTripAndStableLayout},
        {"serialization truncation corruption atomicity", serializationRejectsTruncationTrailingAndCorruptionAtomically},
        {"serialization payload validation", serializationValidatesPayloadEvenWithValidChecksum},
        {"nutrition standalone disabled and partition invariance", nutritionStandaloneAndDisabled},
        {"nutrition Survival source and fitness independence", nutritionSurvivalAndIndependence},
        {"legacy state migration retains regions and quotas", serializationLegacyNutritionMigration},
        {"exact morph removal ignores update threshold", exactMorphRemovalIgnoresUpdateThreshold},
    };
    unsigned failed = 0;
    for (const auto& test : tests) {
        try {
            test.run();
            std::cout << "PASS: " << test.name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "FAIL: " << test.name << ": " << error.what() << '\n';
        } catch (...) {
            ++failed;
            std::cerr << "FAIL: " << test.name << ": unknown exception\n";
        }
    }
    std::cout << (std::size(tests) - failed) << '/' << std::size(tests) << " tests passed\n";
    return failed == 0 ? 0 : 1;
}
