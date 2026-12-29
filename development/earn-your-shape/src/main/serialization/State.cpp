#include "serialization/State.hpp"
#include "common/Validation.hpp"
#include "serialization/Record.hpp"
#include <bit>
#include <limits>

namespace lp {
using detail::require;
using namespace record;
namespace {
void writeRegion(std::vector<std::uint8_t>& bytes, const RegionState& region)
{
    append64(bytes, std::bit_cast<std::uint64_t>(region.condition));
    append64(bytes, std::bit_cast<std::uint64_t>(region.lastActiveDay));
    append64(bytes, std::bit_cast<std::uint64_t>(region.dailyLoad));
}

RegionState readRegion(std::span<const std::uint8_t> bytes, std::size_t& offset) noexcept
{
    const RegionState result{std::bit_cast<double>(read64(bytes, offset)),
        std::bit_cast<double>(read64(bytes, offset + 8)), std::bit_cast<double>(read64(bytes, offset + 16))};
    offset += 24;
    return result;
}
static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
} // namespace
std::vector<std::uint8_t> encode(const State& state)
{
    require(valid(state), "cannot encode invalid simulation state");
    // LPST 3 appends six muscle triples before the checksum. When absent,
    // preserve schema 2 byte-for-byte, including the 0.3.0 nutrition offsets.
    const auto encodedSize = state.muscles ? regionalStateBytes : baseStateBytes;
    // Schema 2, exactly 192 bytes, all integers and IEEE-754 doubles little endian:
    // [0..3] "LPST", [4..7] u32 schema, [8..11] u32 payload size (176),
    // [12..19] day f64, [20..27] quotaDay i64, then six regions in enum order,
    // each condition f64, lastActiveDay f64, dailyLoad f64 (24 bytes).
    // Nutrition reserve/day f64 follow at offsets 172/180. The final u32 is
    // FNV-1a over every preceding byte, including the header.
    std::vector<std::uint8_t> bytes;
    bytes.reserve(encodedSize);
    bytes.insert(bytes.end(), {'L', 'P', 'S', 'T'});
    append32(bytes, state.muscles ? 3 : 2);
    append32(bytes, static_cast<std::uint32_t>(encodedSize - overhead));
    append64(bytes, std::bit_cast<std::uint64_t>(state.day));
    append64(bytes, std::bit_cast<std::uint64_t>(state.quotaDay));
    for (const auto& region : state.regions) writeRegion(bytes, region);
    append64(bytes, std::bit_cast<std::uint64_t>(state.nutrition.reserve));
    append64(bytes, std::bit_cast<std::uint64_t>(state.nutrition.day));
    if (state.muscles) for (const auto& muscle : *state.muscles) writeRegion(bytes, muscle);
    append32(bytes, checksum(bytes));
    return bytes;
}

bool decode(std::span<const std::uint8_t> bytes, State& result) noexcept
{
    if (!matches(bytes, "LPST", regionalStateBytes)) return false;
    const auto version = read32(bytes, 4);
    const bool legacy = version == 1;
    const auto size = legacy ? legacyStateBytes : version == 2 ? baseStateBytes :
        version == 3 ? regionalStateBytes : 0;
    if (bytes.size() != size) return false;
    State candidate{};
    candidate.day = std::bit_cast<double>(read64(bytes, 12));
    candidate.quotaDay = std::bit_cast<std::int64_t>(read64(bytes, 20));
    std::size_t offset = 28;
    for (auto& region : candidate.regions) region = readRegion(bytes, offset);
    candidate.nutrition = legacy ? NutritionState{0.0, candidate.day} : NutritionState{
        std::bit_cast<double>(read64(bytes, offset)), std::bit_cast<double>(read64(bytes, offset + 8))};
    if (version == 3) {
        offset += 16;
        for (auto& muscle : candidate.muscles.emplace()) muscle = readRegion(bytes, offset);
    }
    if (!valid(candidate)) {
        return false;
    }
    result = candidate;
    return true;
}
} // namespace lp
