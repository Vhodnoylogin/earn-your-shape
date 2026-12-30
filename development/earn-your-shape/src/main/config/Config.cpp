#include "Parsing.hpp"
#include <algorithm>
#include <fstream>

namespace lp {
namespace config {
double number(const Json& value) {
    require(value.is_number(), "Expected numeric setting");
    const double result = value.get<double>();
    require(std::isfinite(result), "Non-finite setting");
    return result;
}
Regions regions(const Json& object, Regions fallback, MuscleWeights* muscles) {
    require(object.is_object(), "Region settings must be an object");
    for (const auto& [key, value] : object.items()) {
        if (muscles) {
            const auto muscle = std::find(muscleNames.begin(), muscleNames.end(), key);
            if (muscle != muscleNames.end()) {
                (*muscles)[static_cast<std::size_t>(muscle - muscleNames.begin())] = number(value);
                continue;
            }
        }
        const auto region = std::find(regionNames.begin(), regionNames.end(), key);
        if (region == regionNames.end()) throw std::invalid_argument("Unknown region: " + key);
        fallback[static_cast<std::size_t>(region - regionNames.begin())] = number(value);
    }
    return fallback;
}

namespace {
Json read(const std::filesystem::path& path) {
    require(std::filesystem::file_size(path) <= maxBytes, "Configuration file exceeds 1 MiB");
    std::ifstream file(path);
    if (!file.good()) throw std::invalid_argument("Cannot open configuration: " + path.string());
    return Json::parse(file);
}

Configuration configuration(const Json& settingsData, const Json& profiles, std::string_view preview = {}) {
    Configuration result;
    const auto& male = settingsData.at("maleProfile").get_ref<const std::string&>();
    const auto& female = settingsData.at("femaleProfile").get_ref<const std::string&>();
    bool regional = false;
    require(profiles.is_array() && profiles.size() <= 128, "Invalid body profile catalogue");
    for (const auto& data : profiles) {
        auto p = profile(data);
        // Keeping an unused regional profile on disk must not upgrade saves.
        if (p.id == preview || p.id == male || p.id == female) {
            for (const auto& morph : p.morphs)
                if (morph.muscleAbove != MuscleWeights{} || morph.muscleBelow != MuscleWeights{}) regional = true;
        }
        const auto id = p.id;
        if (!result.profiles.emplace(id, std::move(p)).second) throw std::invalid_argument("Duplicate profile: " + id);
    }
    result.settings = settings(settingsData, regional);
    auto checkSelection = [&](const std::string& id) {
        const auto it = result.profiles.find(id);
        if (it == result.profiles.end()) throw std::invalid_argument("Selected profile is missing: " + id);
        if (!it->second.supported) throw std::invalid_argument("Selected profile has no verified morphs: " + id);
    };
    checkSelection(result.settings.maleProfile);
    checkSelection(result.settings.femaleProfile);
    return result;
}
} // namespace

Configuration fromJson(const Json& envelope, std::string_view preview) {
    require(envelope.is_object(), "Configuration envelope must be an object");
    return configuration(envelope.at("settings"), envelope.at("profiles"), preview);
}
} // namespace config

Configuration parseConfiguration(std::string_view json, std::string_view preview) {
    detail::require(json.size() <= config::maxBytes, "Configuration exceeds 1 MiB");
    return config::fromJson(config::Json::parse(json), preview);
}

Configuration loadConfiguration(const std::filesystem::path& directory) {
    const auto settingsData = config::read(directory / "settings.json");
    std::vector<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::directory_iterator(directory / "profiles"))
        if (entry.is_regular_file() && entry.path().extension() == ".json") paths.push_back(entry.path());
    detail::require(paths.size() <= 128, "Too many body profiles");
    std::sort(paths.begin(), paths.end());
    auto profiles = config::Json::array();
    profiles.get_ref<config::Json::array_t&>().reserve(paths.size());
    for (const auto& path : paths) profiles.push_back(config::read(path));
    return config::configuration(settingsData, profiles);
}
} // namespace lp
