#pragma once
#include <filesystem>

namespace lp::test {
inline const auto sourceRoot = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
inline const auto mainResources = sourceRoot / "main/resources";
inline const auto testResources = sourceRoot / "test/resources";
} // namespace lp::test
