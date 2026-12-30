#include "adapters/survival-mode/SurvivalMode.hpp"

#include <limits>
#include <stdexcept>

namespace {
using namespace lp;
constexpr NutritionRules automatic{NutritionMode::automatic};
struct Globals {
    std::optional<float> enabled{1.0F}, hunger{145.0F}, maximum{600.0F}, stage{80.0F};
    std::optional<float> operator()(std::uint32_t id, std::string_view name) const {
        if (id == 0x826 && name == "Survival_ModeEnabled") return enabled;
        if (id == 0x81A && name == "Survival_HungerNeedValue") return hunger;
        if (id == 0x80C && name == "Survival_HungerNeedMaxValue") return maximum;
        if (id == 0x806 && name == "Survival_HungerStage1Value") return stage;
        throw std::runtime_error("unexpected official global");
    }
};
void check(bool condition, const char* reason)
{
    if (!condition) throw std::runtime_error(reason);
}

void checkSurvivalModeImproved()
{
    // SMI 1.7.1 overrides the values of the official globals. Test both
    // sides of its stage boundary and a value below vanilla's threshold.
    constexpr NutritionRules rules{NutritionMode::survival};
    const auto smi = [](float hunger) {
        return survival::sample(Globals{1.0F, hunger, 468.0F, 40.0F});
    };
    const auto start = smi(60.0F);
    check(nutritionSource(rules, start) == NutritionSource::survival, "SMI provider");
    check(start.hunger == 60.0F / 468.0F && start.wellFedThreshold == 40.0F / 468.0F,
        "SMI values must be read from the installed globals");
    for (float value : {60.0F, 40.0F}) {
        check(feedNutrition({}, 0., 1., rules, smi(value)).reserve == 0., "premature surplus");
    }
    check(feedNutrition({}, 0., 1., rules, smi(39.0F)).reserve == 1. / 3. / 14.,
        "SMI well-fed meal must count once");
    check(advanceNutrition({}, 1., rules, smi(468.0F)).reserve == -1. / 14.,
        "SMI maximum hunger must drive one day of deficit");
    const auto off = survival::sample(Globals{0.0F, 0.0F, 468.0F, 40.0F});
    check(nutritionSource(rules, off) == NutritionSource::unavailable &&
              feedNutrition({}, 1., 1., rules, off).reserve == 0.,
        "disabled Survival must pause the selected provider");
}
} // namespace

int main()
{
    check(survival::plugin == "ccQDRSSE001-SurvivalMode.esl", "wrong official master");
    checkSurvivalModeImproved();
    const auto normal = survival::sample(Globals{});
    check(normal == SurvivalSample{true, true, 145.0f / 600.0f, 80.0f / 600.0f},
        "normalized official hunger changed");
    check(nutritionSource(automatic, normal) == NutritionSource::survival, "official provider ignored");
    check(nutritionSource(automatic, {}) == NutritionSource::standalone, "absent provider");
    check(nutritionSource(automatic, survival::sample(Globals{0.0F})) == NutritionSource::standalone,
        "disabled provider");

    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float inf = std::numeric_limits<float>::infinity();
    for (auto g : {Globals{std::nullopt}, Globals{nan}, Globals{2.0F}}) {
        auto sample = survival::sample(g);
        check(!sample.modeKnown && nutritionSource(automatic, sample) == NutritionSource::unavailable,
            "unreadable mode must not start standalone hunger");
    }
    for (auto g : {Globals{1.0F, std::nullopt}, Globals{1.0F, -1.0F}, Globals{1.0F, 601.0F}, Globals{1.0F, nan},
             Globals{1.0F, 50.0F, inf}, Globals{1.0F, 0.0F, 0.0F}, Globals{1.0F, 55.0F, 600.0F, -1.0F}, Globals{1.0F, 0.0F, 600.0F, 600.0F},
             Globals{1.0F, 0.0F, 600.0F, nan}, Globals{1.0F, 55.0F, std::nullopt}, Globals{1.0F, 55.0F, 600.0F, std::nullopt}}) {
        auto sample = survival::sample(g);
        check(sample.modeKnown && sample.enabled && !sample.available &&
            nutritionSource(automatic, sample) == NutritionSource::unavailable,
            "invalid globals must suspend nutrition");
    }
}
