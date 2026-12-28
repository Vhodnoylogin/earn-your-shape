#pragma once

#include "../../config/Parsing.hpp"

namespace lp::editor {
using config::Json;
using detail::require;

Json dispatch(const Json& request, std::size_t bytes);
Json describe(const Configuration& config, const Profile& profile);
} // namespace lp::editor
