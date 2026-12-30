#include "common/Ascii.hpp"
#include "morphs/Projection.hpp"
#include "common/Validation.hpp"
#include <limits>

namespace lp {
bool sameMorphIdentity(std::string_view left, std::string_view right) noexcept
{
    return sameAsciiName(left, right);
}
std::string_view responseName(Response response) noexcept
{
    switch (response) {
    case Response::linear: return "linear";
    case Response::signedSmoothstep: return "signedSmoothstep";
    }
    return "invalid";
}

bool valid(const Profile& profile) noexcept
{
    if (!detail::validName(profile.id) ||
        (!profile.supported && !profile.morphs.empty()) ||
        (profile.schemaVersion != 1 && profile.schemaVersion != 2) ||
        responseName(profile.athleticResponse) == "invalid" || responseName(profile.nutritionResponse) == "invalid") {
        return false;
    }
    constexpr double floatLimit = static_cast<double>(std::numeric_limits<float>::max());
    for (std::size_t index = 0; index < profile.morphs.size(); ++index) {
        const auto& morph = profile.morphs[index];
        if (!detail::validName(morph.name) ||
            !std::isfinite(morph.minimum) || !std::isfinite(morph.maximum) ||
            morph.minimum > 0.0 || morph.maximum < 0.0 ||
            morph.minimum > morph.maximum || morph.minimum < -floatLimit || morph.maximum > floatLimit ||
            !std::isfinite(morph.nutritionBelow) || !std::isfinite(morph.nutritionAbove) ||
            (morph.athleticResponse && responseName(*morph.athleticResponse) == "invalid") ||
            (morph.nutritionResponse && responseName(*morph.nutritionResponse) == "invalid")) {
            return false;
        }
        for (std::size_t previous = 0; previous < index; ++previous) {
            if (sameMorphIdentity(profile.morphs[previous].name, morph.name)) {
                return false;
            }
        }
        for (std::size_t i = 0; i < muscleCount; ++i) {
            if (!std::isfinite(morph.muscleAbove[i]) || !std::isfinite(morph.muscleBelow[i]) ||
                (profile.schemaVersion == 1 && (morph.muscleAbove[i] != 0.0 || morph.muscleBelow[i] != 0.0)))
                return false;
        }
        for (std::size_t i = 0; i < regionCount; ++i) {
            if (!std::isfinite(morph.below[i]) || !std::isfinite(morph.above[i])) {
                return false;
            }
        }
    }
    return true;
}

} // namespace lp
