#include "Protocol.hpp"
#include "serialization/State.hpp"

namespace lp::editor {
Json describe(const Configuration& config, const Profile& profile) {
    const bool regional = config.settings.regional;
    auto activities = Json::array();
    for (const auto& [name, activity] : config.settings.activities) {
        const bool seconds = name == "walk" || name == "run" || name == "sprint" ||
                             name == "swim" || name == "sneak";
        const bool event = name == "melee" || name == "powerAttack" || name == "archery" || name == "block";
        activities.push_back({{"activity", name},
            {"unit", seconds ? "realSeconds" : event ? "events" : "integrationEvents"},
            {"scale", activity.scale}, {"weights", activity.weights}, {"energyPerUnit", activity.energyPerUnit},
            {"perUnit", activityCoefficients(activity)}});
        if (activity.muscles) {
            for (double weight : *activity.muscles) {
                activities.back()["weights"].push_back(weight);
                activities.back()["perUnit"].push_back(weight * activity.scale);
            }
        }
    }
    auto morphs = Json::array();
    for (const auto& morph : profile.morphs) {
        morphs.push_back({{"name", morph.name}, {"above", morph.above}, {"below", morph.below},
                         {"nutritionAbove", morph.nutritionAbove}, {"nutritionBelow", morph.nutritionBelow},
                         {"minimum", morph.minimum}, {"maximum", morph.maximum}});
        if (regional && profile.schemaVersion == 2) {
            for (double gain : morph.muscleAbove) morphs.back()["above"].push_back(gain);
            for (double gain : morph.muscleBelow) morphs.back()["below"].push_back(gain);
        }
    }
    const auto& rules = config.settings.rules;
    const auto& nutrition = config.settings.nutrition;
    Json result{{"schema", 1}, {"ok", true}, {"profile", profile.id}, {"regionOrder", regionNames},
        {"activityMatrix", {{"rows", std::move(activities)}}},
        {"morphMatrix", {{"rows", std::move(morphs)}}},
        {"rules", {{"gain", rules.gain}, {"decay", rules.decay},
                   {"graceDays", rules.graceDays}, {"dailyLimit", rules.dailyLimit}}},
        {"nutrition", {{"mode", nutritionModeName(nutrition.mode)}, {"basalPerDay", nutrition.basalPerDay},
            {"reserveDays", nutrition.reserveDays}, {"foodPortion", nutrition.foodPortion}, {"maxMeal", nutrition.maxMeal}}},
        {"stateCodec", {{"schema", 2}, {"bytes", baseStateBytes}, {"legacySchemas", {1}}}},
        {"clock", {{"unit", "gameDays"}, {"mode", "explicit"}, {"activityAdvancesTime", false}}}};
    if (regional) {
        result["stateCodec"] = {{"schema", 3}, {"bytes", regionalStateBytes}, {"legacySchemas", {1, 2}}};
        for (std::size_t i = 0; i < muscleCount; ++i) {
            result["regionOrder"].push_back(muscleNames[i]);
            result["muscleParents"][muscleNames[i]] = regionNames[parentIndex(i)];
        }
    }
    if (profile.schemaVersion == 2) {
        Json outputs = Json::array(), athletic = Json::array(), reserve = Json::array();
        for (const auto& morph : profile.morphs) {
            outputs.push_back({{"name", morph.name}, {"minimum", morph.minimum}, {"maximum", morph.maximum}});
            Json above = Json::object(), below = Json::object();
            for (std::size_t i = 0; i < regionCount; ++i) {
                if (morph.above[i] != 0.0) above[regionNames[i]] = morph.above[i];
                if (morph.below[i] != 0.0) below[regionNames[i]] = morph.below[i];
            }
            for (std::size_t i = 0; i < muscleCount; ++i) {
                if (morph.muscleAbove[i] != 0.0) above[muscleNames[i]] = morph.muscleAbove[i];
                if (morph.muscleBelow[i] != 0.0) below[muscleNames[i]] = morph.muscleBelow[i];
            }
            if (!above.empty() || !below.empty()) {
                Json row{{"output", morph.name}};
                if (!above.empty()) row["above"] = std::move(above);
                if (!below.empty()) row["below"] = std::move(below);
                if (morph.athleticResponse) row["response"] = responseName(*morph.athleticResponse);
                athletic.push_back(std::move(row));
            }
            if (morph.nutritionAbove != 0.0 || morph.nutritionBelow != 0.0) {
                Json row{{"output", morph.name}};
                if (morph.nutritionAbove != 0.0) row["above"] = {{"reserve", morph.nutritionAbove}};
                if (morph.nutritionBelow != 0.0) row["below"] = {{"reserve", morph.nutritionBelow}};
                if (morph.nutritionResponse) row["response"] = responseName(*morph.nutritionResponse);
                reserve.push_back(std::move(row));
            }
        }
        // Preserve the legacy merged-row description for existing consumers.
        // Export this definition to retain both authoring layers and responses.
        result["profileDefinition"] = {{"schema", 2}, {"id", profile.id}, {"description", profile.description},
            {"supported", profile.supported}, {"outputs", std::move(outputs)},
            {"matrices", {{"athletic", {{"response", responseName(profile.athleticResponse)}, {"rows", std::move(athletic)}}},
                          {"nutrition", {{"response", responseName(profile.nutritionResponse)}, {"rows", std::move(reserve)}}}}}};
    }
    return result;
}
} // namespace lp::editor
