#include "living_physique/Workbench.hpp"
#include "living_physique/Activity.hpp"
#include "living_physique/Simulation.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lp {
namespace {
using Json = nlohmann::json;
constexpr std::size_t maximumRequest = 1024 * 1024;
void require(bool value, const char* message) {
    if (!value) throw std::invalid_argument(message);
}
double number(const Json& value) {
    require(value.is_number(), "Expected a finite number");
    const auto result = value.get<double>();
    require(std::isfinite(result), "Expected a finite number");
    return result;
}
State readState(const Json& value) {
    require(value.is_array() && (value.size() == legacyStateBytes ||
        value.size() == baseStateBytes || value.size() == regionalStateBytes),
        "Expected LPST v1, v2 or v3 state length");
    std::vector<std::uint8_t> bytes;
    bytes.reserve(value.size());
    for (const auto& byte : value) {
        require(byte.is_number_integer(), "State bytes must be integers 0..255");
        require(byte >= 0 && byte <= 255, "State bytes must be integers 0..255");
        bytes.push_back(byte.get<std::uint8_t>());
    }
    State state;
    require(decode(bytes, state), "Invalid or corrupt LPST state");
    return state;
}
Json detector(const Json& request, const std::string& operation) {
    std::string_view activity;
    if (operation == "movement") {
        const auto& s = request.at("sample");
        MovementSample sample{
            number(s.at("seconds")), number(s.at("distance")),
            s.at("sameSpace").get<bool>(), s.at("paused").get<bool>(),
            s.at("mounted").get<bool>(), s.at("swimming").get<bool>(),
            s.at("sprinting").get<bool>(), s.at("sneaking").get<bool>(),
            s.at("running").get<bool>(), s.at("locomoting").get<bool>()};
        activity = movementActivity(sample, number(request.at("tickSeconds")));
    } else {
        activity = combatActivity(request.at("ranged").get<bool>(), request.at("melee").get<bool>(),
            request.at("unarmed").get<bool>(), request.at("power").get<bool>(), request.at("bash").get<bool>());
    }
    return {{"schema", 1}, {"ok", true}, {"activity", activity}};
}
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
        {"stateCodec", {{"schema", 2}, {"bytes", 192}, {"legacySchemas", {1}}}},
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
using Loads = std::array<double, regionCount + muscleCount>;
Json effects(const State& before, const State& advanced, const State& after,
             const Rules& rules, const std::string& activity, double units, const Loads& requested) {
    auto regions = Json::object();
    const auto row = [&](std::string_view name, std::size_t i,
                         const RegionState& b, const RegionState& a, const RegionState& r) {
        regions[name] = {{"before", b.condition}, {"after", r.condition},
            {"decayDelta", a.condition - b.condition}, {"trainingDelta", r.condition - a.condition},
            {"requestedLoad", requested[i]},
            {"acceptedLoad", r.dailyLoad - a.dailyLoad},
            {"cappedLoad", std::max(0.0, requested[i] - (r.dailyLoad - a.dailyLoad))},
            {"remainingDailyLoad", std::max(0.0, rules.dailyLimit - r.dailyLoad)}};
    };
    for (std::size_t i = 0; i < regionCount; ++i)
        row(regionNames[i], i, before.regions[i], advanced.regions[i], after.regions[i]);
    if (after.muscles)
        for (std::size_t i = 0; i < muscleCount; ++i)
            row(muscleNames[i], regionCount + i, muscleState(before, i), muscleState(advanced, i), muscleState(after, i));
    return {{"fromDay", before.day}, {"toDay", after.day}, {"elapsedDays", after.day - before.day},
        {"activity", activity.empty() ? Json(nullptr) : Json(activity)},
        {"units", activity.empty() ? Json(nullptr) : Json(units)}, {"regions", std::move(regions)}};
}
Json dispatch(const Json& request) {
    require(request.is_object() && request.at("schema").is_number_integer() && request.at("schema") == 1,
            "Expected request schema 1");
    const auto operation = request.at("op").get<std::string>();
    if (operation == "movement" || operation == "combat") return detector(request, operation);
    require(operation == "describe" || operation == "initial" || operation == "advance" || operation == "activity" ||
        operation == "evaluate" || operation == "encode" || operation == "decode" || operation == "feed", "Unknown workbench operation");
    const auto id = request.at("profile").get<std::string>();
    const auto config = parseConfiguration(request.at("config").dump(), id);
    require(config.settings.enabled, "Simulation configuration is disabled");
    const auto selected = config.profiles.find(id);
    require(selected != config.profiles.end(), "Selected workbench profile is missing");
    require(selected->second.supported, "Selected workbench profile has no verified morphs");
    if (operation == "describe") return describe(config, selected->second);
    SurvivalSample survival;
    if (request.contains("survival")) {
        const auto& sample = request.at("survival");
        survival.available = sample.at("available").get<bool>();
        survival.enabled = sample.at("enabled").get<bool>();
        survival.hunger = number(sample.at("hunger"));
        if (sample.contains("modeKnown")) survival.modeKnown = sample.at("modeKnown").get<bool>();
        if (sample.contains("wellFedThreshold")) survival.wellFedThreshold = number(sample.at("wellFedThreshold"));
    }
    const auto source = nutritionSource(config.settings.nutrition, survival);
    auto state = operation == "initial" ? initialState(number(request.at("day"))) : readState(request.at("state"));
    if (config.settings.regional) enableMuscles(state);
    Json changes = nullptr;
    if (operation == "advance" || operation == "activity" || operation == "feed") {
        Action action;
        std::string name;
        Loads requested{};
        double units{};
        if (operation == "activity") {
            name = request.at("activity").get<std::string>();
            const auto activity = config.settings.activities.find(name);
            require(activity != config.settings.activities.end(), "Unknown activity");
            units = number(request.at("units"));
            require(units > 0 && units <= 10000, "Activity units must be >0..10000");
            action = Exercise{activity->second, units};
            const auto base = activityCoefficients(activity->second);
            std::copy(base.begin(), base.end(), requested.begin());
            if (state.muscles) {
                const auto& a = activity->second;
                for (std::size_t i = 0; i < muscleCount; ++i)
                    requested[regionCount + i] = a.muscles ? (*a.muscles)[i] * a.scale : base[parentIndex(i)];
            }
            for (auto& load : requested) load *= units;
        } else if (operation == "feed") {
            action = Meal{number(request.at("portions"))};
        }
        const auto before = state;
        StepEffects step;
        state = simulate(before, number(request.at("day")), config.settings.rules,
            config.settings.nutrition, survival, survival, action, &step);
        changes = effects(before, step.beforeAction, state, config.settings.rules, name, units, requested);
        changes["nutrition"] = {{"before", before.nutrition.reserve}, {"after", state.nutrition.reserve},
            {"delta", state.nutrition.reserve - before.nutrition.reserve},
            {"energyPortions", step.energyPortions}, {"deficitDays", step.deficitDays}};
    }
    Json regions = Json::object();
    const auto row = [&](std::string_view name, const RegionState& r) {
        regions[name] = {{"condition", r.condition}, {"lastActiveDay", r.lastActiveDay}, {"dailyLoad", r.dailyLoad}};
    };
    for (std::size_t i = 0; i < regionCount; ++i) row(regionNames[i], state.regions[i]);
    if (state.muscles)
        for (std::size_t i = 0; i < muscleCount; ++i) row(muscleNames[i], (*state.muscles)[i]);
    return {{"schema", 1}, {"ok", true}, {"state", encode(state)}, {"day", state.day},
        {"regions", std::move(regions)}, {"morphs", evaluate(state, *selected->second.projection,
            nutritionActive(source))}, {"profile", id},
        {"nutrition", {{"reserve", state.nutrition.reserve}, {"day", state.nutrition.day},
            {"source", nutritionSourceName(source)}}},
        {"effects", std::move(changes)}};
}
} // namespace

std::string workbenchRequest(std::string_view request) noexcept {
    try {
        require(request.size() <= maximumRequest, "Request exceeds 1 MiB");
        const auto output = dispatch(Json::parse(request)).dump();
        require(output.size() <= 2 * maximumRequest, "Response exceeds 2 MiB");
        return output;
    } catch (const std::exception& error) {
        try {
            return Json{{"schema", 1}, {"ok", false}, {"error", std::string(error.what()).substr(0, 512)}}.dump();
        } catch (...) {
            return R"({"schema":1,"ok":false,"error":"Workbench allocation failure"})";
        }
    } catch (...) {
        return R"({"schema":1,"ok":false,"error":"Unknown workbench failure"})";
    }
}
} // namespace lp

namespace {
std::string response;
constexpr char emergency[] = R"({"schema":1,"ok":false,"error":"Workbench transport failure"})";
bool transportFailed{};
}
extern "C" const char* lp_request(const char* request, std::size_t size) noexcept {
    try {
        transportFailed = false;
        if (!request) response = lp::workbenchRequest({});
        else response = lp::workbenchRequest({request, size});
        return response.c_str();
    } catch (...) {
        transportFailed = true;
        return emergency;
    }
}
extern "C" std::size_t lp_response_size() noexcept {
    return transportFailed ? sizeof(emergency) - 1 : response.size();
}
