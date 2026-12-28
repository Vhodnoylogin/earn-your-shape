#include "Protocol.hpp"
#include "living_physique/Activity.hpp"
#include "living_physique/Simulation.hpp"
#include <algorithm>
#include <cmath>

namespace lp::editor {
namespace {
double number(const Json& value) {
    require(value.is_number(), "Expected a finite number");
    const auto result = value.get<double>();
    require(std::isfinite(result), "Expected a finite number");
    return result;
}
State readState(const Json& value) {
    require(value.is_array() && (value.size() == 176 || value.size() == 192),
        "State must contain 176 legacy or 192 current LPST bytes");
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
Json detector(const Json& request, std::string_view operation) {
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

Json effects(const State& before, const State& advanced, const State& after,
             const Rules& rules, const std::string& activity, double units, const Regions& requested) {
    auto regions = Json::object();
    for (std::size_t i = 0; i < regionCount; ++i) {
        const auto& b = before.regions[i];
        const auto& a = advanced.regions[i];
        const auto& r = after.regions[i];
        regions[regionNames[i]] = {{"before", b.condition}, {"after", r.condition},
            {"decayDelta", a.condition - b.condition}, {"trainingDelta", r.condition - a.condition},
            {"requestedLoad", requested[i]},
            {"acceptedLoad", r.dailyLoad - a.dailyLoad},
            {"cappedLoad", std::max(0.0, requested[i] - (r.dailyLoad - a.dailyLoad))},
            {"remainingDailyLoad", std::max(0.0, rules.dailyLimit - r.dailyLoad)}};
    }
    return {{"fromDay", before.day}, {"toDay", after.day}, {"elapsedDays", after.day - before.day},
        {"activity", activity.empty() ? Json(nullptr) : Json(activity)},
        {"units", activity.empty() ? Json(nullptr) : Json(units)}, {"regions", std::move(regions)}};
}
} // namespace

Json dispatch(const Json& request, std::size_t bytes) {
    require(request.is_object() && request.at("schema").is_number_integer() && request.at("schema") == 1,
            "Expected request schema 1");
    const auto operation = request.at("op").get<std::string>();
    if (operation == "movement" || operation == "combat") return detector(request, operation);
    require(operation == "describe" || operation == "initial" || operation == "advance" || operation == "activity" ||
        operation == "evaluate" || operation == "encode" || operation == "decode" || operation == "feed", "Unknown workbench operation");
    const auto& envelope = request.at("config");
    // Preserve the original limit on *serialized* configurations. Only number
    // spellings can grow during a compact UTF-8 round trip. Even the longest
    // finite binary64 spelling fits 32 bytes, so small inputs need no dump.
    if (bytes > config::maxBytes / 32)
        require(envelope.dump().size() <= config::maxBytes, "Configuration exceeds 1 MiB");
    const auto catalog = config::fromJson(envelope);
    require(catalog.settings.enabled, "Simulation configuration is disabled");
    const auto id = request.at("profile").get<std::string>();
    const auto selected = catalog.profiles.find(id);
    require(selected != catalog.profiles.end(), "Selected workbench profile is missing");
    require(selected->second.supported, "Selected workbench profile has no verified morphs");
    if (operation == "describe") return describe(catalog, selected->second);
    SurvivalSample survival;
    if (request.contains("survival")) {
        const auto& sample = request.at("survival");
        survival.available = sample.at("available").get<bool>();
        survival.enabled = sample.at("enabled").get<bool>();
        survival.hunger = number(sample.at("hunger"));
        if (sample.contains("modeKnown")) survival.modeKnown = sample.at("modeKnown").get<bool>();
        if (sample.contains("wellFedThreshold")) survival.wellFedThreshold = number(sample.at("wellFedThreshold"));
    }
    const auto source = nutritionSource(catalog.settings.nutrition, survival);
    auto state = operation == "initial" ? initialState(number(request.at("day"))) : readState(request.at("state"));
    Json changes = nullptr;
    if (operation == "advance" || operation == "activity" || operation == "feed") {
        Action action;
        std::string name;
        Regions requested{};
        double units{};
        if (operation == "activity") {
            name = request.at("activity").get<std::string>();
            const auto activity = catalog.settings.activities.find(name);
            require(activity != catalog.settings.activities.end(), "Unknown activity");
            units = number(request.at("units"));
            require(units > 0 && units <= 10000, "Activity units must be >0..10000");
            action = Exercise{activity->second, units};
            requested = activityCoefficients(activity->second);
            for (auto& load : requested) load *= units;
        } else if (operation == "feed") {
            action = Meal{number(request.at("portions"))};
        }
        const auto before = state;
        StepEffects step;
        state = simulate(before, number(request.at("day")), catalog.settings.rules,
            catalog.settings.nutrition, survival, survival, action, &step);
        changes = effects(before, step.beforeAction, state, catalog.settings.rules, name, units, requested);
        changes["nutrition"] = {{"before", before.nutrition.reserve}, {"after", state.nutrition.reserve},
            {"delta", state.nutrition.reserve - before.nutrition.reserve},
            {"energyPortions", step.energyPortions}, {"deficitDays", step.deficitDays}};
    }
    Json regions = Json::object();
    for (std::size_t i = 0; i < regionCount; ++i) {
        const auto& r = state.regions[i];
        regions[regionNames[i]] = {{"condition", r.condition}, {"lastActiveDay", r.lastActiveDay}, {"dailyLoad", r.dailyLoad}};
    }
    return {{"schema", 1}, {"ok", true}, {"state", encode(state)}, {"day", state.day},
        {"regions", std::move(regions)}, {"morphs", evaluate(state, *selected->second.projection,
            nutritionActive(source))}, {"profile", id},
        {"nutrition", {{"reserve", state.nutrition.reserve}, {"day", state.nutrition.day},
            {"source", nutritionSourceName(source)}}},
        {"effects", std::move(changes)}};
}
} // namespace lp::editor
