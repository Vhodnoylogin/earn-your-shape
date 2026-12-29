#pragma once

#include "config/Config.hpp"
#include "common/Validation.hpp"
#include <nlohmann/json.hpp>

namespace lp::config {
using Json = nlohmann::json;
using detail::require;
inline constexpr std::size_t maxBytes = 1024 * 1024;

double number(const Json& value);
Regions regions(const Json& object, Regions fallback = {}, MuscleWeights* muscles = nullptr);
Settings settings(const Json& data, bool regional);
Profile profile(const Json& data);

// The caller owns the input byte limit. Disk, JSONL and WASM share validation.
Configuration fromJson(const Json& envelope, std::string_view preview = {});
} // namespace lp::config
