#pragma once

#include "living_physique/Config.hpp"
#include "../model/Validation.hpp"
#include <nlohmann/json.hpp>

namespace lp::config {
using Json = nlohmann::json;
using detail::require;
inline constexpr std::size_t maxBytes = 1024 * 1024;

double number(const Json& value);
Regions regions(const Json& object, Regions fallback = {});
Settings settings(const Json& data);
Profile profile(const Json& data);

// The caller owns the input byte limit. Disk, JSONL and WASM share validation.
Configuration fromJson(const Json& envelope);
} // namespace lp::config
