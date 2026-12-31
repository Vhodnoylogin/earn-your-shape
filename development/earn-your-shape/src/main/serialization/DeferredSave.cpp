#include "serialization/State.hpp"
#include "serialization/Record.hpp"
#include "scheduling/Checkpoint.hpp"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace lp {
using namespace queue;
using record::read32;
namespace {
using Json = nlohmann::json;
Json sampleJson(const SurvivalSample& s) { return Json::array({s.available, s.enabled, s.hunger, s.wellFedThreshold, s.modeKnown}); }
SurvivalSample sampleFrom(const Json& j) {
    if (!j.is_array() || j.size() != 5 || !j[0].is_boolean() || !j[1].is_boolean() || !j[4].is_boolean()) throw std::invalid_argument("bad sample");
    return {j[0].get<bool>(), j[1].get<bool>(), j[2].get<double>(), j[3].get<double>(), j[4].get<bool>()};
}
Json commandJson(const DeferredCommand& c) {
    auto row = Json::array({static_cast<unsigned>(c.kind), c.day, c.units,
        Json::array({c.rules.gain, c.rules.decay, c.rules.graceDays, c.rules.dailyLimit}),
        Json::array({static_cast<unsigned>(c.nutrition.mode), c.nutrition.basalPerDay, c.nutrition.reserveDays, c.nutrition.foodPortion, c.nutrition.maxMeal}),
        Json::array({c.activity.weights, c.activity.scale, c.activity.energyPerUnit}), sampleJson(c.sample)});
    const auto& n = c.nutrition;
    if (n.storage != 1 || n.depletion != 1 || n.energy != 1 || n.influence != 1)
        row[4].push_back(Json::array({n.storage, n.depletion, n.energy, n.influence}));
    if (c.kind == CommandKind::fastTravel)
        row.push_back(Json::array({c.travel.inactivityPercent, c.travel.onFoot}));
    return row;
}
Regions regionsFrom(const Json& j) {
    if (!j.is_array() || j.size() != regionCount) throw std::invalid_argument("bad regions");
    Regions result{};
    for (std::size_t i = 0; i < regionCount; ++i) result[i] = j[i].get<double>();
    return result;
}
unsigned unsignedSmall(const Json& j, unsigned maximum) {
    if (!j.is_number_unsigned()) throw std::invalid_argument("bad unsigned field");
    const auto value = j.get<std::uint64_t>();
    if (value > maximum) throw std::invalid_argument("unsigned field out of range");
    return static_cast<unsigned>(value);
}
DeferredCommand commandFrom(const Json& j) {
    if (!j.is_array() || (j.size() != 7 && j.size() != 8) || !j[3].is_array() || j[3].size() != 4 ||
        !j[4].is_array() || (j[4].size() != 5 && j[4].size() != 6) || !j[5].is_array() || j[5].size() != 3) throw std::invalid_argument("bad command");
    DeferredCommand c;
    c.kind = static_cast<CommandKind>(unsignedSmall(j[0], static_cast<unsigned>(CommandKind::fastTravel)));
    if ((c.kind == CommandKind::fastTravel) != (j.size() == 8)) throw std::invalid_argument("bad travel payload");
    if (c.kind == CommandKind::fastTravel) {
        if (!j[7].is_array() || j[7].size() != 2 || !j[7][1].is_boolean()) throw std::invalid_argument("bad travel policy");
        c.travel = {static_cast<std::uint8_t>(unsignedSmall(j[7][0], 100)), j[7][1].get<bool>()};
    }
    c.day = j[1].get<double>(); c.units = j[2].get<double>();
    c.rules = {regionsFrom(j[3][0]), regionsFrom(j[3][1]), j[3][2].get<double>(), j[3][3].get<double>()};
    c.nutrition = {static_cast<NutritionMode>(unsignedSmall(j[4][0], 3)), j[4][1].get<double>(), j[4][2].get<double>(), j[4][3].get<double>(), j[4][4].get<double>()};
    if (j[4].size() == 6) {
        const auto& factors = j[4][5];
        if (!factors.is_array() || factors.size() != 4) throw std::invalid_argument("bad balance");
        c.nutrition.storage = factors[0].get<double>();
        c.nutrition.depletion = factors[1].get<double>();
        c.nutrition.energy = factors[2].get<double>();
        c.nutrition.influence = factors[3].get<double>();
    }
    c.activity = {regionsFrom(j[5][0]), j[5][1].get<double>(), j[5][2].get<double>()}; c.sample = sampleFrom(j[6]);
    return c;
}
std::string stateHex(const State& state) {
    static constexpr char hex[] = "0123456789abcdef";
    const auto bytes = encode(state); std::string result; result.reserve(bytes.size() * 2);
    for (auto byte : bytes) { result += hex[byte >> 4]; result += hex[byte & 15]; }
    return result;
}
State stateFrom(const Json& j) {
    const auto hex = j.get<std::string>();
    if (hex.size() != 384) throw std::invalid_argument("bad state size");
    std::vector<std::uint8_t> bytes; bytes.reserve(hex.size() / 2);
    auto nibble = [](char c) -> unsigned { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; throw std::invalid_argument("bad state hex"); };
    for (std::size_t i = 0; i < hex.size(); i += 2) bytes.push_back(static_cast<std::uint8_t>((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
    State state; if (!decode(bytes, state)) throw std::invalid_argument("bad state payload"); return state;
}
} // namespace
std::vector<std::uint8_t> encodeDeferred(const DeferredCheckpoint& checkpoint) {
    if (!checkpointValid(checkpoint, true)) throw std::invalid_argument("invalid deferred checkpoint");
    Json actors = Json::array();
    bool hasTravel = false;
    for (const auto& actor : checkpoint.actors) {
        Json pending = Json::array();
        for (const auto& command : actor.pending) {
            hasTravel |= command.kind == CommandKind::fastTravel;
            pending.push_back(commandJson(command));
        }
        actors.push_back(Json::array({actor.id, actor.baseId, stateHex(actor.state), actor.observation ? sampleJson(*actor.observation) : Json{},
            actor.active, actor.admissionActive, actor.pauseDay, actor.committedSequence, std::move(pending),
            actor.pendingPause ? commandJson(*actor.pendingPause) : Json{}}));
    }
    const auto payload = Json{{"actors", std::move(actors)}}.dump();
    // Version 3 belongs to the separate regional body experiment.
    return record::wrap("LPDF", hasTravel ? 4 : 2, payload, maxBytes);
}
bool decodeDeferred(std::span<const std::uint8_t> bytes, DeferredCheckpoint& checkpoint) noexcept {
    try {
        if (!record::matches(bytes, "LPDF", maxBytes)) return false;
        const auto version = read32(bytes, 4);
        if (version != 1 && version != 2 && version != 4) return false;
        const bool legacy = version == 1;
        bool hasTravel = false;
        const auto slots = maxOrdinaryActors + static_cast<std::size_t>(!legacy);
        const auto data = Json::parse(bytes.begin() + 12, bytes.end() - 4,
            [](int depth, Json::parse_event_t, Json&) {
                if (depth > 32) throw std::invalid_argument("deferred JSON nesting exceeds limit");
                return true;
            });
        if (!data.is_object() || data.size() != 1 || !data.contains("actors") || !data["actors"].is_array() || data["actors"].size() > slots) return false;
        DeferredCheckpoint candidate;
        std::size_t total{};
        for (const auto& j : data["actors"]) {
            if (!j.is_array() || j.size() != (legacy ? 9 : 10) || !j[4].is_boolean() || !j[5].is_boolean() || !j[7].is_number_unsigned() ||
                !j[8].is_array() || j[8].size() > 1026) return false;
            total += j[8].size(); if (total > maxEvents + slots * 3) return false;
            ActorCheckpoint actor; actor.id = unsignedSmall(j[0], std::numeric_limits<std::uint32_t>::max());
            actor.baseId = unsignedSmall(j[1], std::numeric_limits<std::uint32_t>::max()); actor.state = stateFrom(j[2]);
            if (!j[3].is_null()) actor.observation = sampleFrom(j[3]); actor.active = j[4].get<bool>(); actor.admissionActive = j[5].get<bool>();
            actor.pauseDay = j[6].get<double>(); actor.committedSequence = j[7].get<std::uint64_t>();
            for (const auto& c : j[8]) {
                actor.pending.push_back(commandFrom(c));
                hasTravel |= actor.pending.back().kind == CommandKind::fastTravel;
            }
            if (!legacy && !j[9].is_null()) { actor.pendingPause = commandFrom(j[9]); ++total; if (total > maxEvents + slots * 3) return false; }
            candidate.actors.push_back(std::move(actor));
        }
        if ((version == 4) != hasTravel || !checkpointValid(candidate, !legacy)) return false;
        checkpoint = std::move(candidate);
        return true;
    } catch (...) { return false; }
}
} // namespace lp
