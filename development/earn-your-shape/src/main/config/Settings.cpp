#include "Parsing.hpp"
#include "fitness/Regional.hpp"
#include <algorithm>

namespace lp {
namespace config {
namespace {
void readActors(const Json& data, Settings& s) {
    if (data.contains("actors")) {
        const auto& actors = data.at("actors");
        require(actors.is_object(), "actors must be an object");
        for (const auto& [key, value] : actors.items()) {
            if (key == "player") s.actors.player = value.get<bool>();
            else if (key == "companions") s.actors.companions = value.get<bool>();
            else if (key == "otherNPCs") s.actors.otherNPCs = value.get<bool>();
            else if (key == "allNPCs") (void)value.get<bool>();
            else throw std::invalid_argument("Unknown actor switch: " + key);
        }
        // Old allNPCs was inclusive. An explicit independent switch opts into
        // the new categories; still validate an unused legacy value above.
        if (!actors.contains("otherNPCs") && actors.value("allNPCs", false)) {
            s.actors.companions = true;
            s.actors.otherNPCs = true;
        }
    }
}

void readScheduling(const Json& data, Settings& s) {
    if (data.contains("scheduling")) {
        const auto& scheduling = data.at("scheduling");
        require(scheduling.is_object(), "scheduling must be an object");
        for (const auto& [key, value] : scheduling.items()) {
            if (key == "computeDelaySeconds") s.scheduling.computeDelaySeconds = number(value);
            else if (key == "npcIntervalSeconds") s.scheduling.npcIntervalSeconds = number(value);
            else if (key == "applyBudgetMilliseconds") s.scheduling.applyBudgetMilliseconds = number(value);
            else if (key == "captureBudgetMilliseconds") s.scheduling.captureBudgetMilliseconds = number(value);
            else if (key == "maxApplyPerTick" || key == "captureActorsPerTick") {
                require(value.is_number_integer(), "Scheduling counts must be integers");
                const auto count = value.get<std::int64_t>();
                require(count >= 1 && count <= 256, "Scheduling counts must be 1..256");
                if (key == "maxApplyPerTick") s.scheduling.maxApplyPerTick = static_cast<std::size_t>(count);
                else s.scheduling.captureActorsPerTick = static_cast<std::size_t>(count);
            } else throw std::invalid_argument("Unknown scheduling setting: " + key);
        }
    }
    require(s.scheduling.computeDelaySeconds >= 0.2 && s.scheduling.computeDelaySeconds <= 60,
        "computeDelaySeconds must be 0.2..60");
    require(s.scheduling.npcIntervalSeconds >= 1 && s.scheduling.npcIntervalSeconds <= 3600,
        "npcIntervalSeconds must be 1..3600");
    require(s.scheduling.applyBudgetMilliseconds >= 0.05 && s.scheduling.applyBudgetMilliseconds <= 10,
        "applyBudgetMilliseconds must be 0.05..10");
    require(s.scheduling.captureBudgetMilliseconds >= 0.05 && s.scheduling.captureBudgetMilliseconds <= 10,
        "captureBudgetMilliseconds must be 0.05..10");
}

void readNutrition(const Json& data, Settings& s) {
    if (data.contains("nutrition")) {
        const auto& nutrition = data.at("nutrition");
        require(nutrition.is_object(), "nutrition must be an object");
        for (const auto& [key, value] : nutrition.items()) {
            if (key == "mode") {
                const auto mode = value.get<std::string>();
                if (mode == "off") s.nutrition.mode = NutritionMode::off;
                else if (mode == "standalone") s.nutrition.mode = NutritionMode::standalone;
                else if (mode == "survival") s.nutrition.mode = NutritionMode::survival;
                else if (mode == "auto") s.nutrition.mode = NutritionMode::automatic;
                else throw std::invalid_argument("Unknown nutrition mode: " + mode);
            } else if (key == "basalPerDay") s.nutrition.basalPerDay = number(value);
            else if (key == "reserveDays") s.nutrition.reserveDays = number(value);
            else if (key == "foodPortion") s.nutrition.foodPortion = number(value);
            else if (key == "maxMeal") s.nutrition.maxMeal = number(value);
            else throw std::invalid_argument("Unknown nutrition setting: " + key);
        }
    }
    require(valid(s.nutrition), "Invalid nutrition rules");
}

void readActivities(const Json& data, Settings& s, bool regional) {
    const auto& activities = data.at("activities");
    require(activities.is_object() && activities.size() <= 128, "Invalid activity catalogue");
    s.regional = regional || std::any_of(activities.begin(), activities.end(),
        [](const auto& entry) { return entry.contains("muscles"); });
    for (const auto& [name, entry] : activities.items()) {
        require(name.size() <= 128 && detail::validName(name),
                "Invalid activity name");
        Activity a;
        a.weights = regions(entry.at("regions"));
        a.scale = number(entry.at("scale"));
        if (entry.contains("energyPerUnit")) a.energyPerUnit = number(entry.at("energyPerUnit"));
        require(a.energyPerUnit >= 0 && a.energyPerUnit <= 1000, "Activity energyPerUnit must be 0..1000");
        require(a.scale > 0 && a.scale <= 100, "Activity scale must be >0..100");
        for (double w : a.weights) require(w >= 0 && w <= 1, "Activity weights must be 0..1");
        require(std::any_of(a.weights.begin(), a.weights.end(), [](double w) { return w > 0; }),
                "Activity requires a positive region weight");
        if (s.regional) {
            a.muscles = fitness::exerciseWeights(name, a.weights);
            if (entry.contains("muscles")) {
                const auto& overrides = entry.at("muscles");
                require(overrides.is_object(), "Muscle weights must be an object");
                for (const auto& [key, value] : overrides.items()) {
                    const auto muscle = std::find(muscleNames.begin(), muscleNames.end(), key);
                    require(muscle != muscleNames.end(), "Unknown muscle: " + key);
                    const auto w = number(value);
                    require(w >= 0 && w <= 1, "Muscle weights must be 0..1");
                    (*a.muscles)[static_cast<std::size_t>(muscle - muscleNames.begin())] = w;
                }
            }
        }
        s.activities.emplace(name, a);
    }
}
} // namespace

Settings settings(const Json& data, bool regional) {
    require(data.is_object() && data.at("schema").is_number_integer() && data.at("schema") == 1,
        "Expected schema 1");
    Settings s;
    s.enabled = data.at("enabled").get<bool>();
    readActors(data, s);
    readScheduling(data, s);
    s.maleProfile = data.at("maleProfile").get<std::string>();
    s.femaleProfile = data.at("femaleProfile").get<std::string>();
    s.tickSeconds = number(data.at("tickSeconds"));
    s.morphIntervalSeconds = number(data.at("morphIntervalSeconds"));
    s.morphEpsilon = number(data.at("morphEpsilon"));
    require(s.tickSeconds >= 0.2 && s.tickSeconds <= 10, "tickSeconds must be 0.2..10");
    require(s.morphIntervalSeconds >= s.tickSeconds && s.morphIntervalSeconds <= 60,
            "morphIntervalSeconds must be tickSeconds..60");
    require(s.morphEpsilon > 0 && s.morphEpsilon <= 0.1, "morphEpsilon must be >0..0.1");
    const auto& rules = data.at("rules");
    s.rules.gain = regions(rules.at("gain"), s.rules.gain);
    s.rules.decay = regions(rules.at("decay"), s.rules.decay);
    s.rules.graceDays = number(rules.at("graceDays"));
    s.rules.dailyLimit = number(rules.at("dailyLimit"));
    require(valid(s.rules), "Invalid simulation rules");
    readNutrition(data, s);
    readActivities(data, s, regional);
    return s;
}
} // namespace config
} // namespace lp
