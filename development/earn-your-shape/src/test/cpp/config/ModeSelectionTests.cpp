#include "actors/Selection.hpp"
#include "config/Config.hpp"
#include "mcm/MenuChoices.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

int main() {
    unsigned checks = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks; if (!ok) throw std::runtime_error(message);
    };
    try {
        for (const auto choice : {0, 1, 2})
            check(lp::selectedNutritionMode(choice) == static_cast<lp::NutritionMode>(choice), "Exact three-choice mapping");
        for (const auto invalid : {-1, 3, 4, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()})
            check(!lp::selectedNutritionMode(invalid), "Menu must not select legacy auto or invalid values");
        lp::NutritionRules rules;
        rules.mode = lp::NutritionMode::automatic;
        check(lp::valid(rules), "Legacy auto remains a valid configuration value");
        rules.mode = *lp::selectedNutritionMode(2);
        check(lp::nutritionSource(rules) == lp::NutritionSource::unavailable, "Missing Survival never falls back");
        check(lp::nutritionSource(rules, {true, false, .5, .08}) == lp::NutritionSource::unavailable, "Inactive Survival never falls back");
        check(lp::nutritionSource(rules, {true, true, .5, .08}) == lp::NutritionSource::survival, "Verified active Survival is sole selected source");
        rules.mode = *lp::selectedNutritionMode(1);
        check(lp::nutritionSource(rules, {true, true, .5, .08}) == lp::NutritionSource::standalone, "Explicit own nutrition does not auto-switch");
        rules.mode = *lp::selectedNutritionMode(0);
        check(lp::nutritionSource(rules, {true, true, .5, .08}) == lp::NutritionSource::off, "Fitness-only disables nutrition independently of provider");

        for (std::int32_t index = 0; index < 3; ++index) {
            const auto scope = lp::selectedActorScope(index);
            check(scope.has_value(), "Actor preset is available");
            const auto flags = lp::actorsFor(*scope);
            check(lp::scopeIndex(flags) == index && lp::selected(flags, true, false) &&
                  lp::selected(flags, false, true) == (index >= 1) &&
                  lp::selected(flags, false, false) == (index == 2), "Cumulative scope uses the same actor selection as runtime");
            const auto value = static_cast<std::uint8_t>(index);
            std::optional<lp::ActorScope> restored;
            check(lp::readActorScope(restored, 1, {&value, 1}) && restored == scope &&
                  !lp::readActorScope(restored, 1, {&value, 1}) && restored == scope,
                  "Round-trip one explicit actor scope and reject duplicates");
        }
        for (int mask = 0; mask < 8; ++mask) {
            const lp::ActorSelection flags{bool(mask & 1), bool(mask & 2), bool(mask & 4)};
            const int index = mask == 1 ? 0 : mask == 3 ? 1 : mask == 7 ? 2 : 3;
            check(lp::scopeIndex(flags) == index, "Custom actor flags cannot be mislabelled as a preset");
        }
        for (const auto invalid : {-1, 3, 4, 255, 256, 65537})
            check(!lp::selectedActorScope(invalid), "Invalid scope must not be truncated to a byte");
        auto custom = std::make_shared<lp::Configuration>();
        custom->settings.actors = {false, true, false};
        custom->settings.nutrition.mode = lp::NutritionMode::automatic;
        const std::shared_ptr<const lp::Configuration> file = custom;
        lp::MenuChoices menu;
        check(menu.resolve(file, file) == file, "Old saves leave custom JSON untouched");
        for (int mode = 0; mode <= 2; ++mode) {
            for (int scope = 0; scope <= 2; ++scope) {
                menu.nutrition.choose(*lp::selectedNutritionMode(mode));
                menu.scope = lp::selectedActorScope(scope);
                const auto both = menu.resolve(file, file);
                check(both->settings.nutrition.mode == *lp::selectedNutritionMode(mode) &&
                      lp::scopeIndex(both->settings.actors) == scope && menu.resolve(both, file) == both,
                      "Every pair of menu settings is stable on load and repeated requests");
                auto resetMode = menu;
                resetMode.nutrition.useFile();
                const auto scopeOnly = resetMode.resolve(both, file);
                check(scopeOnly->settings.nutrition.mode == lp::NutritionMode::automatic &&
                      lp::scopeIndex(scopeOnly->settings.actors) == scope, "Reset mode keeps scope");
                auto resetScope = menu;
                resetScope.scope.reset();
                const auto modeOnly = resetScope.resolve(both, file);
                check(modeOnly->settings.nutrition.mode == *lp::selectedNutritionMode(mode) &&
                      !modeOnly->settings.actors.player && modeOnly->settings.actors.companions &&
                      !modeOnly->settings.actors.otherNPCs, "Reset scope restores exact custom flags and keeps mode");
                check(menu.resolve(both, file) == both && file->settings.nutrition.mode == lp::NutritionMode::automatic,
                      "A staged change does not mutate the live selection or file");
                menu.useFile();
                check(menu.resolve(both, file) == file, "Reload restores file authority for both settings");
            }
        }
        lp::NutritionSelection current;
        check(current.needsLegacyRestore() && !current.overrideMode() && !current.recordValue() &&
              current.overrideMode().value_or(lp::NutritionMode::automatic) == lp::NutritionMode::automatic,
            "Legacy absence admits migration and retains the JSON baseline before it");
        for (const auto mode : {lp::NutritionMode::off, lp::NutritionMode::standalone, lp::NutritionMode::survival}) {
            const auto wire = static_cast<std::uint8_t>(mode);
            const auto jsonMode = mode; // Selecting an equal effective mode still establishes explicit authority.
            check(current.choose(mode) && current.choose(mode) && !current.needsLegacyRestore() &&
                  current.overrideMode() == jsonMode && current.recordValue() == wire,
                "Every explicit selection, including Off and a repeated equal choice, is durable");
            const std::array data{*current.recordValue()};
            lp::NutritionSelection staged;
            check(staged.restore(lp::nutritionModeRecordVersion, data) && !staged.needsLegacyRestore() &&
                  staged.overrideMode() == mode && staged.recordValue() == wire,
                "A staged load can immediately resave the exact explicit option");
            const auto newJsonMode = mode == lp::NutritionMode::off ? lp::NutritionMode::standalone : lp::NutritionMode::off;
            check(staged.overrideMode().value_or(newJsonMode) == mode,
                "First effective native configuration uses explicit mode before any legacy Papyrus restore");
        }
        check(!current.choose(lp::NutritionMode::automatic) && !current.choose(static_cast<lp::NutritionMode>(254)) &&
              current.overrideMode() == lp::NutritionMode::survival &&
              current.recordValue() == static_cast<std::uint8_t>(lp::NutritionMode::survival),
            "A refused choice cannot replace the last applied override");

        current.useFile();
        check(!current.needsLegacyRestore() && !current.overrideMode() && current.recordValue() == 0xff &&
              current.overrideMode().value_or(lp::NutritionMode::automatic) == lp::NutritionMode::automatic,
            "Successful JSON reload clears the override and prevents an older MCM setter from regaining authority");
        const std::array<std::uint8_t, 1> fileData{0xff};
        lp::NutritionSelection followed;
        check(followed.restore(lp::nutritionModeRecordVersion, fileData) && !followed.needsLegacyRestore() &&
              !followed.overrideMode() && followed.recordValue() == 0xff,
            "A reloaded follow-JSON choice remains distinct from a legacy missing record");
        check(lp::NutritionSelection{}.needsLegacyRestore() && lp::NutritionSelection{}.recordValue() == std::nullopt,
            "A different legacy world does not inherit the prior save's authority");

        lp::NutritionSelection rejected;
        const std::array<std::uint8_t, 1> standalone{1};
        check(rejected.restore(lp::nutritionModeRecordVersion, standalone), "Set the load rollback baseline");
        for (const auto invalid : std::array<std::uint8_t, 3>{3, 4, 254}) {
            const std::array bytes{invalid};
            check(!rejected.restore(lp::nutritionModeRecordVersion, bytes), "Reject unknown stored mode values");
        }
        const std::array<std::uint8_t, 2> oversized{1, 0};
        check(!rejected.restore(0, standalone) && !rejected.restore(2, standalone) &&
              !rejected.restore(lp::nutritionModeRecordVersion, {}) &&
              !rejected.restore(lp::nutritionModeRecordVersion, oversized) &&
              rejected.overrideMode() == lp::NutritionMode::standalone && rejected.recordValue() == 1 &&
              !rejected.needsLegacyRestore(),
            "Refused framing cannot overwrite a prior valid staged save");
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    std::cout << checks << " three-mode selection checks passed\n";
}
