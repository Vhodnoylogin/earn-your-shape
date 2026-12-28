#pragma once
#include <stdexcept>

namespace lp::test {
// Keep every check active even when NDEBUG is defined.
inline void check(bool success, const char* message)
{
    if (!success) throw std::runtime_error(message);
}
} // namespace lp::test
