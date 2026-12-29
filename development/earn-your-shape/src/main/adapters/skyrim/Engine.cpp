#include "adapters/skyrim/RuntimeImpl.hpp"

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
} // namespace lp
