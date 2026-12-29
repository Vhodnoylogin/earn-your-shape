#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
namespace {
VRStartup::Scene currentScene() {
    auto* ui = RE::UI::GetSingleton();
    if (!ui || paused() || ui->IsModalMenuOpen()) return {};
    for (const auto menu : {"MessageBoxMenu", "CalibrationOptionMenu", "LoadWaitSpinner",
                            "Mist Menu", "Fader Menu", "Console"})
        if (ui->IsMenuOpen(menu)) return {};
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || player->GetFormID() != playerID || !player->Is3DLoaded()) return {};
    const auto* cell = player->GetParentCell();
    if (!cell || !cell->IsAttached()) return {};
    const auto* id = cell->GetFormEditorID();
    if ((!id || !*id) ? !cell->IsExteriorCell() : std::string_view(id) == "VRPlayroom01") return {};
    return {reinterpret_cast<std::uintptr_t>(RE::Main::WorldRootNode()),
            reinterpret_cast<std::uintptr_t>(player->Get3D(false)), cell->GetFormID()};
}
} // namespace

RE::BSEventNotifyControl Runtime::Impl::VRMenus::ProcessEvent(const RE::MenuOpenCloseEvent* event,
    RE::BSTEventSource<RE::MenuOpenCloseEvent>*) {
    if (event && event->menuName.c_str()) startup.menu(event->menuName.c_str(), event->opening);
    return RE::BSEventNotifyControl::kContinue;
}

bool Runtime::Impl::tryInitialVRWorld(std::uint64_t epoch) {
    if (!vrMenus.startup.pending()) return false;
    const auto scene = currentScene();
    std::scoped_lock lock(mutex);
    if (generation != epoch || ready || starting || corrupt || loaded || !config ||
        !vrMenus.startup.consume(scene)) return false;
    starting = true;
    SKSE::log::info("Initial VR world ready after menu transition, cell {:08X}", scene.cell);
    return true;
}
} // namespace lp
