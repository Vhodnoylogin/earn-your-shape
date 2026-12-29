#pragma once

#include "actors/Selection.hpp"
#include "morphs/Projection.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace lp {
struct Scheduling {
    double computeDelaySeconds{2.0};
    double npcIntervalSeconds{15.0};
    double applyBudgetMilliseconds{1.0};
    double captureBudgetMilliseconds{1.0};
    std::size_t maxApplyPerTick{2};
    std::size_t captureActorsPerTick{32};
};
struct Settings {
    bool enabled{true};
    ActorSelection actors;
    Scheduling scheduling;
    Rules rules;
    NutritionRules nutrition;
    std::string maleProfile{"himbo"};
    std::string femaleProfile{"3ba"};
    double tickSeconds{1.0};
    double morphIntervalSeconds{5.0};
    double morphEpsilon{0.002};
    std::map<std::string, Activity, std::less<>> activities;
    bool regional{}; // derived from resolved profile inputs and activities
};
struct Configuration {
    Settings settings;
    std::map<std::string, Profile, std::less<>> profiles;
};
// Complete candidate is validated before its caller replaces the active config.
Configuration loadConfiguration(const std::filesystem::path& directory);
// Pure browser/CLI boundary. Envelope: {settings:<settings.json>,profiles:[...]}.
// Uses exactly the same validators as the filesystem adapter; at most 1 MiB.
// In the editor a third, explicitly previewed profile can also opt in.
Configuration parseConfiguration(std::string_view json, std::string_view preview = {});
} // namespace lp
