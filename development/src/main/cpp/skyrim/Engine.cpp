#include "RuntimeImpl.hpp"

namespace lp {

bool paused() {
    auto* ui = RE::UI::GetSingleton();
    return !ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
        ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME);
}
bool biological(RE::Actor* actor) {
    return actor && !actor->IsDeleted() && !actor->IsDead() &&
        actor->GetActorBase() && actor->GetRace() && actor->GetRace()->HasKeywordString("ActorTypeNPC");
}
bool usable(RE::Actor* actor) { return biological(actor) && actor->Is3DLoaded(); }
ActorEligibility eligibility(RE::Actor* actor, bool trackedHuman, const Configuration& config) {
    if (!actor || !actor->GetActorBase()) return ActorEligibility::excluded;
    const auto& profileName = actor->GetActorBase()->GetSex() == RE::SEX::kFemale ?
        config.settings.femaleProfile : config.settings.maleProfile;
    const auto profile = config.profiles.find(profileName);
    return actorEligibility({
        config.settings.enabled && selected(config.settings.actors,
            actor->GetFormID() == playerID, actor->IsPlayerTeammate()),
        !actor->IsDeleted() && !actor->IsDead(),
        actor->GetRace() && actor->GetRace()->HasKeywordString("ActorTypeNPC"),
        profile != config.profiles.end() && profile->second.supported,
        trackedHuman});
}
ActorEligibility unresolvedEligibility(const Settings& settings, ActorId id,
    std::optional<bool> lastObservedCompanion, bool admissionActive) {
    if (!settings.enabled || id == playerID)
        return unresolvedActorEligibility(settings.enabled && settings.actors.player, admissionActive);
    return unresolvedNPCEligibility(settings.actors.companions, settings.actors.otherNPCs,
        lastObservedCompanion, admissionActive);
}
ServiceClass appearanceService(ActorId id, std::optional<bool> companion) noexcept {
    if (id == playerID) return ServiceClass::player;
    return companion.value_or(false) ? ServiceClass::companion : ServiceClass::ordinary;
}
double gameDay() {
    const auto* calendar = RE::Calendar::GetSingleton();
    return calendar && calendar->gameDaysPassed ? calendar->gameDaysPassed->value : -1;
}
double milliseconds() { return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count(); }
SurvivalSample survivalSample() {
    SurvivalSample sample;
    auto* handler = RE::TESDataHandler::GetSingleton();
    if (!handler) return sample;
    static constexpr std::string_view file = "ccQDRSSE001-SurvivalMode.esl";
    const auto* provider = handler->LookupModByName(file);
    if (!provider || provider->GetCompileIndex() == 0xFF) return sample;
    const auto global = [handler](RE::FormID id, std::string_view editorID) -> const RE::TESGlobal* {
        const auto* result = handler->LookupForm<RE::TESGlobal>(id, file);
        const auto* actual = result ? result->GetFormEditorID() : nullptr;
        return result && actual && editorID == actual && std::isfinite(result->value) ? result : nullptr;
    };
    const auto* mode = global(0x826, "Survival_ModeEnabled");
    if (!mode || (mode->value != 0 && mode->value != 1)) { sample.modeKnown = false; return sample; }
    sample.enabled = mode->value != 0;
    const auto* hunger = global(0x81A, "Survival_HungerNeedValue");
    const auto* maximum = global(0x80C, "Survival_HungerNeedMaxValue");
    const auto* stage1 = global(0x806, "Survival_HungerStage1Value");
    if (!hunger || !maximum || !stage1 || maximum->value <= 0 || hunger->value < 0 ||
        hunger->value > maximum->value || stage1->value < 0 || stage1->value >= maximum->value) return sample;
    sample.available = true;
    sample.hunger = hunger->value / maximum->value;
    sample.wellFedThreshold = stage1->value / maximum->value;
    return sample;
}
} // namespace lp
