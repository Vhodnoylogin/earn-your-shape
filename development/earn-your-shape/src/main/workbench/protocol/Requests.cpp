#include "serialization/State.hpp"
#include "Protocol.hpp"
#include "fitness/Activity.hpp"
#include "simulation/Simulation.hpp"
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
// The same implementation serves both individual requests and ordered
// workbench sequences. Only the caller owns state between requests.
Json evaluateStep(const Json& request, const std::string& operation,
                  const Configuration& config, const Profile& profile, State& state) {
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
    Json changes = nullptr;
    if (operation == "advance" || operation == "activity" || operation == "feed" || operation == "travel") {
        const auto arrival = number(request.at("day"));
        Action action;
        std::string name;
        Regions requested{};
        double units{};
        if (operation == "activity") {
            name = request.at("activity").get<std::string>();
            const auto activity = config.settings.activities.find(name);
            require(activity != config.settings.activities.end(), "Unknown activity");
            units = number(request.at("units"));
            require(units > 0 && units <= 10000, "Activity units must be >0..10000");
            action = Exercise{activity->second, units};
            requested = activityCoefficients(activity->second);
        } else if (operation == "travel") {
            const bool mounted = request.at("mounted").get<bool>();
            const auto trip = config.settings.journey(arrival - state.day,
                {config.settings.travelInactivityPercent, !mounted});
            if (trip.policy.onFoot) {
                name = "walk";
                units = trip.walkingSeconds();
                requested = activityCoefficients(trip.walk);
            }
            action = trip;
        } else if (operation == "feed") {
            if (request.contains("weight")) {
                require(!request.contains("portions"), "Choose weight or portions");
                const auto weight = number(request.at("weight"));
                const auto drink = request.at("drink").get<bool>();
                const auto& rules = config.settings.nutrition;
                action = Meal{source == NutritionSource::standalone ?
                    automaticPortion(rules, weight, drink) : rules.foodPortion};
            } else {
                require(!request.contains("drink"), "Drink needs weight");
                action = Meal{number(request.at("portions"))};
            }
        }
        for (auto& load : requested) load *= units;
        const auto before = state;
        StepEffects step;
        state = simulate(before, arrival, config.settings.rules,
            config.settings.nutrition, survival, survival, action, &step);
        changes = effects(before, step.beforeAction, state, config.settings.rules, name, units, requested);
        if (const auto* trip = std::get_if<FastTravel>(&action))
            changes["travel"] = {{"mounted", request.at("mounted")}, {"walkingSeconds", trip->walkingSeconds()},
                {"inactivityPercent", trip->policy.inactivityPercent}};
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
        {"regions", std::move(regions)}, {"morphs", evaluate(state, *profile.projection,
            nutritionActive(source))}, {"profile", profile.id},
        {"nutrition", {{"reserve", state.nutrition.reserve}, {"day", state.nutrition.day},
            {"source", nutritionSourceName(source)}}},
        {"effects", std::move(changes)}};
}
} // namespace

Json dispatch(const Json& request, std::size_t bytes) {
    require(request.is_object() && request.at("schema").is_number_integer() && request.at("schema") == 1,
            "Expected request schema 1");
    const auto operation = request.at("op").get<std::string>();
    if (operation == "movement" || operation == "combat") return detector(request, operation);
    require(operation == "sequence" || operation == "describe" || operation == "initial" || operation == "advance" || operation == "activity" ||
        operation == "evaluate" || operation == "encode" || operation == "decode" || operation == "feed" ||
        operation == "travel", "Unknown workbench operation");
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
    auto state = operation == "initial" ? initialState(number(request.at("day"))) : readState(request.at("state"));
    if (operation != "sequence") return evaluateStep(request, operation, catalog, selected->second, state);

    // A short group amortizes matrix parsing without caching caller data.
    // Validate every step before returning any result. An error discards the
    // local state and the entire reply, including any successful prefix.
    const auto& steps = request.at("steps");
    require(steps.is_array() && !steps.empty() && steps.size() <= 16, "Sequence needs 1..16 steps");
    auto results = Json::array();
    for (const auto& step : steps) {
        const auto op = step.at("op").get<std::string>();
        require(op == "advance" || op == "activity" || op == "feed" || op == "travel", "Invalid sequence operation");
        for (const auto& [key, value] : step.items()) {
            require(key == "op" || key == "day" || key == "survival" ||
                (op == "feed" && (key == "weight" || key == "drink")) ||
                (op == "travel" ? key == "mounted" : key == "activity" || key == "units" || key == "portions"),
                "Invalid sequence field");
        }
        results.push_back(evaluateStep(step, op, catalog, selected->second, state));
    }
    return {{"schema", 1}, {"ok", true}, {"results", std::move(results)}};
}
} // namespace lp::editor
