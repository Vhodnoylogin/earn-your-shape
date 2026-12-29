#include "scheduling/Deferred.hpp"
#include "simulation/Simulation.hpp"
#include "workbench/Workbench.hpp"
#include "serialization/Record.hpp"
#include "serialization/State.hpp"
#include "config/Config.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using Json = nlohmann::json;
using namespace std::chrono_literals;

void check(bool value, const char* what) {
    if (!value) throw std::runtime_error(what);
}

Json catalog() {
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "main/resources";
    auto settings = Json::parse(std::ifstream(root / "settings.json"));
    settings["maleProfile"] = settings["femaleProfile"] = "probe";
    settings["nutrition"]["mode"] = "standalone";
    auto profile = Json::parse(R"({
        "schema":2, "id":"probe", "supported":true, "description":"Test",
        "outputs":[{"name":"front","minimum":-0.4,"maximum":0.6},
                   {"name":"back","minimum":-1,"maximum":1}],
        "matrices":{
            "athletic":{"response":"linear","rows":[
                {"output":"front","above":{"arms":0.25,"biceps":0.75},"below":{"biceps":-0.3}},
                {"output":"back","above":{"triceps":1},"below":{"triceps":-1}}]},
            "nutrition":{"rows":[{"output":"front","above":{"reserve":0.5}}]}}
        })");
    return {{"settings", settings}, {"profiles", Json::array({profile})}};
}

void rejects(const Json& input) {
    try { (void)lp::parseConfiguration(input.dump()); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("bad configuration accepted");
}

void inputs() {
    auto data = catalog();
    const auto cfg = lp::parseConfiguration(data.dump());
    const auto& p = cfg.profiles.at("probe");
    check(cfg.settings.regional && cfg.settings.activities.at("block").muscles, "regional preset off");
    auto state = lp::initialState(7);
    state.regions[0].condition = 0.5;
    check(lp::evaluate(state, p).at("front") == 0.5F, "migrated parent");
    lp::enableMuscles(state);
    auto& groups = *state.muscles;
    groups[0].condition = -1.0;
    groups[1].condition = 0.75;
    state.nutrition.reserve = 1.0;
    check(lp::evaluate(state, p).at("front") == -0.175F &&
        lp::evaluate(state, p, true).at("front") == 0.325F, "signed reduction and reserve");
    groups[0].condition = 1.0;
    check(lp::evaluate(state, p, true).at("front") == 0.6F, "common bound");
    auto edited = p;
    edited.morphs[1].muscleAbove[1] = 0.5;
    check(lp::evaluate(state, edited).at("back") == 0.375F, "stale bound plan");
    auto store = data;
    auto plain = data["profiles"][0];
    plain["id"] = "plain";
    plain["matrices"]["athletic"]["rows"] = Json::array();
    store["profiles"].push_back(plain);
    store["settings"]["maleProfile"] = store["settings"]["femaleProfile"] = "plain";
    check(!lp::parseConfiguration(store.dump()).settings.regional &&
        lp::parseConfiguration(store.dump(), "probe").settings.regional,
        "inactive profile changed saves or disabled explicit preview");
    auto& archery = data["settings"]["activities"]["archery"];
    archery["muscles"] = {{"forearms", 1.0}, {"triceps", 0.0}};
    auto overrides = lp::parseConfiguration(data.dump()).settings.activities.at("archery");
    check((*overrides.muscles)[1] == 0 && (*overrides.muscles)[2] == 1 &&
        (*overrides.muscles)[0] == overrides.weights[0], "sparse overrides");
    archery["muscles"]["triceps"] = -0.01;
    rejects(data);
    archery["muscles"]["triceps"] = 1.01;
    rejects(data);
    archery["muscles"] = {{"arms", 1.0}};
    rejects(data);
    archery.erase("muscles");
    auto bad = data;
    bad["profiles"][0]["matrices"]["athletic"]["rows"][0]["above"]["unknown"] = 1;
    rejects(bad);
    bad = data;
    bad["profiles"][0]["matrices"]["nutrition"]["rows"][0]["above"]["lats"] = 1;
    rejects(bad);
    bad = data;
    bad["settings"]["rules"]["gain"]["biceps"] = 0.05;
    rejects(bad);
}

void exercise() {
    const auto config = lp::parseConfiguration(catalog().dump());
    const auto& s = config.settings;
    const auto start = lp::initialState(0);
    const auto perform = [&](std::string_view name, double units) {
        const auto& a = s.activities.at(std::string(name));
        auto result = lp::simulate(start, 0, s.rules, s.nutrition, {}, {}, lp::Exercise{a, units});
        auto old = a;
        old.muscles.reset();
        auto control = lp::simulate(start, 0, s.rules, s.nutrition, {}, {}, lp::Exercise{old, units});
        auto base = result;
        base.muscles.reset();
        check(lp::encode(base) == lp::encode(control), "duplicate activity, energy or altered base");
        return *result.muscles;
    };
    const auto bow = perform("archery", 60);
    const auto block = perform("block", 60);
    const auto hammer = perform("smithing", 60);
    const auto melee = perform("melee", 60);
    const auto walk = perform("walk", 500);
    const auto sneak = perform("sneak", 250);
    check(bow[0].condition > bow[1].condition && block[0].condition < block[1].condition,
        "pull and block not distinguished");
    check(hammer[2].condition == hammer[0].condition && hammer[2].condition > hammer[1].condition,
        "hammer stroke unbalanced grip and elbow");
    check(melee[2].condition > melee[0].condition && bow[3].condition > hammer[3].condition,
        "grip and lats not distinguished");
    check(walk[4].condition > walk[5].condition && sneak[4].condition < sneak[5].condition,
        "calves and glutes not distinguished");
    auto previous = lp::initialState(4);
    previous.regions[0] = {0.44, 3.5, 0.9};
    auto activity = s.activities.at("archery");
    activity.muscles = lp::MuscleWeights{1, 0, 0, 0, 0, 0};
    auto next = lp::trainActivity(previous, 4, 80, activity, s.rules);
    const auto& m = *next.muscles;
    check(m[0].dailyLoad == 1 && m[1].dailyLoad == 0.9 && m[1].condition == 0.44 &&
        m[0].lastActiveDay == 4 && m[1].lastActiveDay == 3.5, "quota or clock migration");
    auto rested = lp::advance(next, 5, s.rules);
    check((*rested.muscles)[0].condition == m[0].condition && (*rested.muscles)[1].condition < m[1].condition &&
        (*rested.muscles)[0].dailyLoad == 0, "individual inactivity or midnight");
    next.nutrition.reserve = -1;
    auto hungry = lp::simulate(next, 4.25, s.rules, s.nutrition, {}, {}, lp::Exercise{activity, 10});
    check((*hungry.muscles)[0].condition < m[0].condition, "starvation did not affect muscle");
    lp::NutritionRules survival = s.nutrition;
    survival.mode = lp::NutritionMode::survival;
    const lp::SurvivalSample unavailable{};
    auto paused = lp::simulate(next, 4.25, s.rules, survival, unavailable, unavailable);
    check((*paused.muscles)[0].condition == m[0].condition, "missing provider caused deficit");
}

void reseal(std::vector<std::uint8_t>& bytes) {
    bytes.resize(bytes.size() - 4);
    lp::record::append32(bytes, lp::record::checksum(bytes));
}

void saves() {
    auto state = lp::initialState(8);
    check(lp::encode(state).size() == 192, "base encoding changed");
    lp::enableMuscles(state);
    (*state.muscles)[0] = {0.57, 7.5, 0.13};
    (*state.muscles)[1] = {-0.67, 7.0, 0};
    const auto bytes = lp::encode(state);
    lp::State restored;
    check(bytes.size() == 336 && bytes[4] == 3 && lp::decode(bytes, restored) &&
        lp::encode(restored) == bytes, "LPST v3 roundtrip");
    for (std::size_t n = 0; n < bytes.size(); ++n)
        check(!lp::decode(std::span(bytes).first(n), restored), "short LPST accepted");
    auto corrupt = bytes;
    corrupt[4] = 2;
    reseal(corrupt);
    check(!lp::decode(corrupt, restored), "v3 accepted as v2");
    corrupt = bytes;
    const auto nan = std::bit_cast<std::array<std::uint8_t, 8>>(std::numeric_limits<double>::quiet_NaN());
    std::copy(nan.begin(), nan.end(), corrupt.begin() + 188);
    reseal(corrupt);
    check(!lp::decode(corrupt, restored) && lp::encode(restored) == bytes, "invalid muscle or non-atomic decode");

    lp::ActorCheckpoint actor;
    actor.id = lp::playerActorId;
    actor.state = lp::initialState(8);
    check(lp::encodeDeferred({{actor}})[4] == 2, "LPDF v2 changed");
    lp::DeferredCommand curl;
    curl.kind = lp::CommandKind::activity;
    curl.day = 8;
    curl.units = 35;
    curl.activity = lp::parseConfiguration(catalog().dump()).settings.activities.at("archery");
    actor.pending.push_back(curl);
    lp::DeferredCheckpoint checkpoint;
    const auto pending = lp::encodeDeferred({{actor}});
    check(pending[4] == 3 && lp::decodeDeferred(pending, checkpoint) &&
        lp::encodeDeferred(checkpoint) == pending, "resolved pending load lost");
    corrupt = pending;
    corrupt[4] = 2;
    reseal(corrupt);
    check(!lp::decodeDeferred(corrupt, checkpoint) && lp::encodeDeferred(checkpoint) == pending,
        "regional command in old envelope");
    lp::Deferred worker;
    check(worker.restore(checkpoint) && worker.waitIdle(5s), "regional replay timeout");
    auto expected = lp::trainActivity(actor.state, 8, 35, curl.activity, curl.rules);
    const auto reloaded = worker.state(actor.id);
    check(reloaded && lp::encode(reloaded->state) == lp::encode(expected), "pending load replay");
    lp::DeferredCommand pause;
    pause.day = 8;
    check(worker.setActive(actor.id, false, pause, 0ms), "pause");
    pause.day = 13;
    check(worker.setActive(actor.id, true, pause, 0ms) && worker.waitIdle(5s), "resume");
    auto frozen = worker.state(actor.id)->state;
    check((*frozen.muscles)[1].lastActiveDay == 13 &&
        (*frozen.muscles)[1].condition == (*expected.muscles)[1].condition, "pause erased regional grace");
    const auto committed = lp::encodeDeferred(worker.snapshot());
    check(committed[4] == 3 && lp::decodeDeferred(committed, checkpoint) &&
        lp::encode(checkpoint.actors.at(0).state) == lp::encode(frozen), "committed muscles lost");
}

void editor() {
    const auto call = [](Json request) {
        request["config"] = catalog();
        request["profile"] = "probe";
        request["schema"] = 1;
        const auto out = Json::parse(lp::workbenchRequest(request.dump()));
        check(out.at("ok") == true, "workbench rejected regional input");
        return out;
    };
    const auto d = call({{"op", "describe"}});
    check(d.at("stateCodec").at("bytes") == 336 && d.at("regionOrder").size() == 12 &&
        d.at("morphMatrix").at("rows")[0].at("above").size() == 12 &&
        d.at("profileDefinition").at("matrices").at("athletic").at("rows")[0].at("above").at("biceps") == 0.75,
        "editor lost muscle weights");
    const auto a = call({{"op", "activity"}, {"day", 5}, {"state", lp::encode(lp::initialState(5))},
        {"activity", "block"}, {"units", 50}});
    check(a.at("state").size() == 336 && a.at("effects").at("regions").size() == 12 &&
        a.at("morphs").at("front") < a.at("morphs").at("back"), "editor effects");
    const auto b = call({{"op", "decode"}, {"state", a.at("state")}});
    check(a.at("morphs") == b.at("morphs") && a.at("regions") == b.at("regions"), "editor restore");
}
} // namespace

int main() {
    try {
        inputs();
        exercise();
        saves();
        editor();
        std::cout << "Regional muscle tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
