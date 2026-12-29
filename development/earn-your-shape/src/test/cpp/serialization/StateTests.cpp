#include "model/CoreCases.hpp"
#include <bit>

namespace lp::test::core {
void write32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes[offset++] = static_cast<std::uint8_t>(value >> shift);
    }
}

void write64(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value)
{
    for (unsigned shift = 0; shift < 64; shift += 8) {
        bytes[offset++] = static_cast<std::uint8_t>(value >> shift);
    }
}

void repairChecksum(std::vector<std::uint8_t>& bytes)
{
    std::uint32_t checksum = 2166136261u;
    for (std::size_t i = 0; i < bytes.size() - 4; ++i) {
        checksum = (checksum ^ bytes[i]) * 16777619u;
    }
    write32(bytes, bytes.size() - 4, checksum);
}

lp::State serializableState()
{
    auto state = lp::initialState(123.75);
    for (std::size_t i = 0; i < lp::regionCount; ++i) {
        auto& region = state.regions[i];
        region.condition = -1.0 + static_cast<double>(i) * 0.4;
        region.lastActiveDay = 100.0 + static_cast<double>(i) * 0.5;
        region.dailyLoad = static_cast<double>(i) * 0.125;
    }
    return state;
}

void serializationRoundTripAndStableLayout()
{
    const auto state = serializableState();
    const auto bytes = lp::encode(state);
    check(bytes.size() == 192, "unexpected schema 2 byte count");
    check(bytes[0] == 'L' && bytes[1] == 'P' && bytes[2] == 'S' && bytes[3] == 'T',
          "wire magic changed");
    check(bytes[4] == 2 && bytes[5] == 0 && bytes[6] == 0 && bytes[7] == 0,
          "schema not little endian");
    check(bytes[8] == 176 && bytes[9] == 0 && bytes[10] == 0 && bytes[11] == 0,
          "payload size not explicit little endian");
    check(bytes[20] == 123 && bytes[21] == 0 && bytes[27] == 0,
          "quota day encoding changed");
    check(bytes[28 + 6] == 0xf0 && bytes[28 + 7] == 0xbf,
          "condition double not IEEE-754 little endian");
    auto restored = lp::initialState(0);
    check(lp::decode(bytes, restored), "round trip decode failed");
    check(same(state, restored), "round trip changed state fields");
    check(lp::encode(restored) == bytes, "re-encode not byte stable");
    for (const auto& extra : {lp::initialState(0), lp::initialState(0.999),
                              lp::initialState(std::nextafter(9223372036854775808.0, 0.0))}) {
        check(lp::decode(lp::encode(extra), restored), "boundary state round trip failed");
        check(same(extra, restored), "boundary state changed on round trip");
    }
}

void serializationRejectsTruncationTrailingAndCorruptionAtomically()
{
    const auto bytes = lp::encode(serializableState());
    const auto sentinel = lp::initialState(987.5);
    auto destination = sentinel;
    for (std::size_t length = 0; length < bytes.size(); ++length) {
        check(!lp::decode(std::span<const std::uint8_t>(bytes.data(), length), destination),
              "truncated payload accepted");
        check(same(destination, sentinel), "truncated decode changed destination");
    }
    auto changed = bytes;
    changed.push_back(0);
    check(!lp::decode(changed, destination), "trailing byte accepted");
    check(same(destination, sentinel), "trailing-byte decode changed destination");
    for (std::size_t offset = 0; offset < bytes.size(); ++offset) {
        changed = bytes;
        changed[offset] ^= 1;
        check(!lp::decode(changed, destination), "single-bit corruption accepted");
        check(same(destination, sentinel), "corrupt decode changed destination");
    }
}

void serializationValidatesPayloadEvenWithValidChecksum()
{
    const auto bytes = lp::encode(serializableState());
    const auto sentinel = lp::initialState(987.5);
    auto destination = sentinel;
    auto mustReject = [&](std::vector<std::uint8_t> changed) {
        repairChecksum(changed);
        check(!lp::decode(changed, destination), "semantically corrupt payload accepted");
        check(same(destination, sentinel), "invalid payload changed destination");
    };
    auto changed = bytes;
    changed[0] = 'X';
    mustReject(changed);
    changed = bytes;
    write32(changed, 4, 3);
    mustReject(changed);
    changed = bytes;
    write32(changed, 8, 159);
    mustReject(changed);
    for (const double invalidDay : {nan, infinity, -1.0, 9223372036854775808.0}) {
        changed = bytes;
        write64(changed, 12, std::bit_cast<std::uint64_t>(invalidDay));
        mustReject(changed);
    }
    changed = bytes;
    write64(changed, 20, 124);
    mustReject(changed);
    for (const double badCondition : {nan, infinity, -1.01, 1.01}) {
        changed = bytes;
        write64(changed, 28, std::bit_cast<std::uint64_t>(badCondition));
        mustReject(changed);
    }
    changed = bytes;
    write64(changed, 36, std::bit_cast<std::uint64_t>(124.0));
    mustReject(changed);
    changed = bytes;
    write64(changed, 44, std::bit_cast<std::uint64_t>(-0.1));
    mustReject(changed);
    for (const double invalidReserve : {nan, infinity, -1.01, 1.01}) {
        changed = bytes;
        write64(changed, 172, std::bit_cast<std::uint64_t>(invalidReserve));
        mustReject(changed);
    }
    for (const double invalidClock : {nan, infinity, -1.0, 124.0}) {
        changed = bytes;
        write64(changed, 180, std::bit_cast<std::uint64_t>(invalidClock));
        mustReject(changed);
    }
}

void serializationLegacyNutritionMigration()
{
    const auto original = serializableState();
    auto bytes = lp::encode(original);
    // Exact historical schema-1 payload: unchanged first 160 payload bytes.
    bytes.erase(bytes.begin() + 172, bytes.begin() + 188);
    write32(bytes, 4, 1);
    write32(bytes, 8, 160);
    repairChecksum(bytes);
    check(bytes.size() == 176, "legacy fixture layout");
    auto restored = lp::initialState(0);
    check(lp::decode(bytes, restored), "legacy schema no longer loads");
    check(same(original, restored), "legacy muscle/quota migration lost data");
    near(restored.nutrition.reserve, 0);
    near(restored.nutrition.day, restored.day);
    check(lp::encode(restored).size() == 192, "legacy state was not upgraded on write");
    const auto sentinel = restored;
    bytes[28] ^= 1;
    check(!lp::decode(bytes, restored) && same(sentinel, restored), "corrupt legacy decode not atomic");
}
} // namespace lp::test::core
