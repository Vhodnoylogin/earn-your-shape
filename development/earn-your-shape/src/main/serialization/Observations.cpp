#include "serialization/Record.hpp"
#include "scheduling/Observation.hpp"
#include "scheduling/Deferred.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace lp {
namespace {
using Json = nlohmann::json;
constexpr std::size_t maximumBytes = 1024 * 1024;
bool boundedDepth(std::span<const std::uint8_t> json) noexcept {
    bool quoted{}, escaped{};
    unsigned depth{};
    for (const auto byte : json) {
        if (quoted) {
            if (escaped) escaped = false;
            else if (byte == '\\') escaped = true;
            else if (byte == '"') quoted = false;
        } else if (byte == '"') quoted = true;
        else if (byte == '[' || byte == '{') {
            if (++depth > 8) return false;
        } else if (byte == ']' || byte == '}') {
            if (!depth) return false;
            --depth;
        }
    }
    return !quoted && !depth;
}
std::uint32_t unsigned32(const Json& value) {
    if (!value.is_number_integer() || (!value.is_number_unsigned() && value.get<std::int64_t>() < 0))
        throw std::invalid_argument("Observation integer required");
    const auto result = value.get<std::uint64_t>();
    if (result > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("Observation integer overflow");
    return static_cast<std::uint32_t>(result);
}
double number(const Json& value) {
    if (!value.is_number()) throw std::invalid_argument("Observation number required");
    const auto result = value.get<double>();
    if (!std::isfinite(result)) throw std::invalid_argument("Observation finite number required");
    return result;
}
} // namespace
using record::read32;
std::uint32_t observationVersion(std::span<const Observation> observations) noexcept {
    return std::ranges::any_of(observations, [](const Observation& o) { return o.travel.has_value(); })
        ? travelObservationVersion : observationSchemaVersion;
}
std::vector<std::uint8_t> encodeObservations(std::span<const Observation> observations) {
    if (observations.size() > ObservationInbox::capacity)
        throw std::invalid_argument("Too many observations");
    const auto schema = observationVersion(observations);
    auto payload = Json::array();
    for (const auto& observation : observations) {
        if (!valid(observation)) throw std::invalid_argument("Invalid observation");
        const auto origin = [](const ObservationOrigin& value) {
            return Json::array({static_cast<unsigned>(value.state), value.base, value.race});
        };
        const auto sample = observation.foodSample ? Json::array({observation.foodSample->available,
            observation.foodSample->enabled, observation.foodSample->hunger,
            observation.foodSample->wellFedThreshold, observation.foodSample->modeKnown}) : Json(nullptr);
        const auto rules = observation.foodRules ? Json::array({static_cast<unsigned>(observation.foodRules->mode),
            observation.foodRules->basalPerDay, observation.foodRules->reserveDays,
            observation.foodRules->foodPortion, observation.foodRules->maxMeal}) : Json(nullptr);
        payload.push_back(Json::array({static_cast<unsigned>(observation.kind), observation.actor,
            observation.target, observation.source, observation.blocked, observation.power,
            observation.bash, observation.activity, observation.units, observation.day,
            origin(observation.actorOrigin), origin(observation.targetOrigin), sample, rules}));
        if (schema >= travelObservationVersion)
            payload.back().push_back(observation.travel ? Json::array({
                observation.travel->inactivityPercent, observation.travel->onFoot}) : Json(nullptr));
    }
    const auto json = payload.dump();
    return record::wrap("LPIN", schema, json, maximumBytes);
}
bool decodeObservations(std::span<const std::uint8_t> bytes, std::vector<Observation>& observations,
    std::uint32_t expectedVersion) noexcept {
    try {
        if (!record::matches(bytes, "LPIN", maximumBytes)) return false;
        const auto schema = read32(bytes, 4);
        if (schema < 1 || schema > travelObservationVersion || (expectedVersion && schema != expectedVersion)) return false;
        const auto payload = bytes.subspan(12, bytes.size() - 16);
        if (!boundedDepth(payload)) return false;
        const auto root = Json::parse(payload.begin(), payload.end());
        if (!root.is_array() || root.size() > ObservationInbox::capacity) return false;
        constexpr std::size_t fields[] = {10, 12, 13, 14, 15};
        std::vector<Observation> candidate;
        candidate.reserve(root.size());
        for (const auto& row : root) {
            if (!row.is_array() || row.size() != fields[schema - 1]) return false;
            const auto kind = unsigned32(row[0]);
            if (kind > static_cast<unsigned>(ObservationKind::fastTravel)) return false;
            Observation observation;
            observation.kind = static_cast<ObservationKind>(kind);
            observation.actor = unsigned32(row[1]);
            observation.target = unsigned32(row[2]);
            observation.source = unsigned32(row[3]);
            observation.blocked = row[4].get<bool>();
            observation.power = row[5].get<bool>();
            observation.bash = row[6].get<bool>();
            observation.activity = row[7].get<std::string>();
            observation.units = number(row[8]);
            observation.day = number(row[9]);
            if (schema >= 2) {
                const auto origin = [](const Json& value) {
                    if (!value.is_array() || value.size() != 3) throw std::invalid_argument("Invalid observation origin");
                    const auto state = unsigned32(value[0]);
                    if (state > static_cast<unsigned>(OriginState::invalidated)) throw std::invalid_argument("Invalid origin state");
                    return ObservationOrigin{static_cast<OriginState>(state), unsigned32(value[1]), unsigned32(value[2])};
                };
                observation.actorOrigin = origin(row[10]); observation.targetOrigin = origin(row[11]);
            }
            if (schema >= 3 && !row[12].is_null()) {
                const auto& sample = row[12];
                if (!sample.is_array() || sample.size() != 5 || !sample[0].is_boolean() ||
                    !sample[1].is_boolean() || !sample[4].is_boolean()) return false;
                observation.foodSample = SurvivalSample{sample[0].get<bool>(), sample[1].get<bool>(),
                    number(sample[2]), number(sample[3]), sample[4].get<bool>()};
            }
            if (schema >= 4 && !row[13].is_null()) {
                const auto& rules = row[13];
                if (!rules.is_array() || rules.size() != 5) return false;
                const auto mode = unsigned32(rules[0]);
                if (mode > static_cast<unsigned>(NutritionMode::automatic)) return false;
                observation.foodRules = NutritionRules{static_cast<NutritionMode>(mode),
                    number(rules[1]), number(rules[2]), number(rules[3]), number(rules[4])};
            }
            if (schema >= travelObservationVersion && !row[14].is_null()) {
                const auto& trip = row[14];
                if (!trip.is_array() || trip.size() != 2 || !trip[1].is_boolean()) return false;
                const auto percent = travelRate(unsigned32(trip[0]));
                if (!percent) return false;
                observation.travel = TravelPolicy{*percent, trip[1].get<bool>()};
            }
            if (!valid(observation)) return false;
            candidate.push_back(std::move(observation));
        }
        if (schema == travelObservationVersion && observationVersion(candidate) != schema) return false;
        observations.swap(candidate);
        return true;
    } catch (...) { return false; }
}
} // namespace lp
