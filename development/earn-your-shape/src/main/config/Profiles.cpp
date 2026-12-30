#include "Parsing.hpp"
#include <algorithm>
#include <bitset>

namespace lp::config {
namespace {
constexpr std::size_t maxProfileOutputs = 512;

void keys(const Json& object, std::initializer_list<std::string_view> allowed) {
    require(object.is_object(), "Expected configuration object");
    for (const auto& [key, value] : object.items()) {
        (void)value;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
            throw std::invalid_argument("Unknown profile field: " + key);
    }
}
Response response(const Json& value) {
    const auto name = value.get<std::string>();
    if (name == "linear") return Response::linear;
    if (name != "signedSmoothstep") throw std::invalid_argument("Unknown profile response: " + name);
    return Response::signedSmoothstep;
}

void readLegacy(const Json& data, Profile& p) {
    require(!data.contains("outputs") && !data.contains("matrices"), "Mixed profile layouts");
    require(data.at("morphs").is_array() && data.at("morphs").size() <= maxProfileOutputs, "Invalid morph list");
    p.morphs.reserve(data.at("morphs").size());
    for (const auto& entry : data.at("morphs")) {
        MorphRule m;
        m.name = entry.at("name").get<std::string>();
        if (entry.contains("below")) m.below = regions(entry.at("below"));
        if (entry.contains("above")) m.above = regions(entry.at("above"));
        if (entry.contains("nutritionBelow")) m.nutritionBelow = number(entry.at("nutritionBelow"));
        if (entry.contains("nutritionAbove")) m.nutritionAbove = number(entry.at("nutritionAbove"));
        if (entry.contains("minimum")) m.minimum = number(entry.at("minimum"));
        if (entry.contains("maximum")) m.maximum = number(entry.at("maximum"));
        p.morphs.push_back(std::move(m));
    }
}

void readLayer(const Json& matrices, Profile& p, bool nutrition) {
    const auto& layer = matrices.at(nutrition ? "nutrition" : "athletic");
    keys(layer, {"response", "rows"});
    auto& defaultResponse = nutrition ? p.nutritionResponse : p.athleticResponse;
    if (layer.contains("response")) defaultResponse = response(layer.at("response"));
    const auto& rows = layer.at("rows");
    require(rows.is_array() && rows.size() <= maxProfileOutputs, "Invalid matrix rows");
    std::bitset<maxProfileOutputs> seen;
    for (const auto& row : rows) {
        keys(row, {"output", "above", "below", "response"});
        const auto name = row.at("output").get<std::string>();
        const auto target = std::find_if(p.morphs.begin(), p.morphs.end(), [&](const auto& m) {
            return sameMorphIdentity(name, m.name);
        });
        if (target == p.morphs.end()) throw std::invalid_argument("Undeclared matrix output: " + name);
        const auto index = static_cast<std::size_t>(target - p.morphs.begin());
        if (seen.test(index)) throw std::invalid_argument("Duplicate output row in one matrix: " + name);
        seen.set(index);
        auto& overrideResponse = nutrition ? target->nutritionResponse : target->athleticResponse;
        if (row.contains("response")) overrideResponse = response(row.at("response"));
        for (const bool above : {false, true}) {
            const auto side = row.find(above ? "above" : "below");
            if (side == row.end()) continue;
            const auto& coefficients = *side;
            if (nutrition) {
                keys(coefficients, {"reserve"});
                auto& value = above ? target->nutritionAbove : target->nutritionBelow;
                if (coefficients.contains("reserve")) value = number(coefficients.at("reserve"));
            } else {
                auto& muscles = above ? target->muscleAbove : target->muscleBelow;
                (above ? target->above : target->below) = regions(coefficients, {}, &muscles);
            }
        }
    }
}

void readMatrices(const Json& data, Profile& p) {
    keys(data, {"schema", "id", "description", "supported", "outputs", "matrices"});
    const auto& outputs = data.at("outputs");
    require(outputs.is_array() && outputs.size() <= maxProfileOutputs, "Invalid output list");
    p.morphs.reserve(outputs.size());
    for (const auto& output : outputs) {
        keys(output, {"name", "minimum", "maximum"});
        MorphRule m;
        m.name = output.at("name").get<std::string>();
        m.minimum = number(output.at("minimum")); m.maximum = number(output.at("maximum"));
        p.morphs.push_back(std::move(m));
    }
    const auto& matrices = data.at("matrices");
    keys(matrices, {"athletic", "nutrition"});
    require(matrices.size() == 2, "Both authoring matrices are required");
    readLayer(matrices, p, false);
    readLayer(matrices, p, true);
}
} // namespace

Profile profile(const Json& data) {
    require(data.is_object() && data.at("schema").is_number_integer(), "Expected profile schema");
    require(data.at("schema") == 1 || data.at("schema") == 2, "Expected profile schema 1 or 2");
    Profile p;
    p.schemaVersion = data.at("schema").get<unsigned>();
    p.id = data.at("id").get<std::string>();
    p.description = data.at("description").get<std::string>();
    p.supported = data.at("supported").get<bool>();
    if (p.schemaVersion == 1) readLegacy(data, p);
    else readMatrices(data, p);
    if (p.supported && p.morphs.empty()) throw std::invalid_argument("Supported profile needs morphs: " + p.id);
    compileProfile(p);  // Validates the complete profile before constructing the projection.
    return p;
}
} // namespace lp::config
