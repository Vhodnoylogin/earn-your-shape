#include "papyrus/Bindings.hpp"
#include "adapters/skyrim/Runtime.hpp"
#include "adapters/skyrim/Readback.hpp"
#include <spdlog/sinks/basic_file_sink.h>
#include <atomic>

#if !defined(HAS_SKYRIM_MULTI_TARGETING) || !defined(ENABLE_SKYRIM_VR) || !defined(ENABLE_SKYRIM_AE) || !defined(ENABLE_SKYRIM_SE)
#error Build Earn Your Shape with all three CommonLib runtime families.
#endif

namespace {
using lp::Runtime;
constexpr std::uint32_t serializationID = 0x4859504C; // LPYH, project namespace
std::atomic<Runtime*> readbackRuntime{};

bool isGame(const SKSE::QueryInterface* skse) {
    return skse && !skse->IsEditor();
}

void message(SKSE::MessagingInterface::Message* m) {
    auto& runtime = Runtime::get();
    switch (m->type) {
    case SKSE::MessagingInterface::kPostPostLoad: runtime.connect(); break;
    case SKSE::MessagingInterface::kDataLoaded: runtime.startTimer(); break;
    case SKSE::MessagingInterface::kPreLoadGame: runtime.suspend(); break;
    case SKSE::MessagingInterface::kNewGame: runtime.beginSession(true); break;
    case SKSE::MessagingInterface::kPostLoadGame:
        if (m->data) runtime.beginSession();
        break;
    default: break;
    }
}
} // namespace

// PluginVersionData keeps the unused runtime list zeroed. CommonLib handles
// both sides of the 1.6.629 layout change in this multi-target build.
SKSE_PLUGIN_VERSION = [] {
    SKSE::PluginVersionData version{};
    version.PluginVersion({LP_VERSION_MAJOR, LP_VERSION_MINOR, LP_VERSION_PATCH, 0});
    version.PluginName("LivingPhysique");
    version.AuthorName("Vhodnoylogin");
    version.UsesAddressLibrary();
    version.UsesNoStructs();
    return version;
}();

SKSE_PLUGIN_QUERY(const SKSE::QueryInterface* skse, SKSE::PluginInfo* info) {
    if (!info || !isGame(skse)) return false;
    info->infoVersion = SKSE::PluginInfo::kVersion;
    info->name = SKSEPlugin_Version.GetPluginName().data();
    info->version = SKSEPlugin_Version.GetPluginVersion().pack();
    return true;
}
extern "C" __declspec(dllexport) std::uint32_t LP_CopyActorReadbackV1(
    std::uint32_t actor, lp::ReadbackV1* output, std::uint32_t outputBytes) noexcept {
    if (!actor || !output || outputBytes != sizeof(lp::ReadbackV1)) return 0;
    const auto* runtime = readbackRuntime.load();
    try { return runtime && runtime->copyReadback(actor, *output) ? 1 : 0; }
    catch (...) { return 0; }
}
SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse) {
    if (!isGame(skse)) return false;
    try {
        if (const auto directory = SKSE::log::log_directory()) {
            auto logger = std::make_shared<spdlog::logger>("LivingPhysique",
                std::make_shared<spdlog::sinks::basic_file_sink_mt>((*directory / "LivingPhysique.log").string(), true));
            spdlog::set_default_logger(std::move(logger));
            spdlog::set_level(spdlog::level::info);
            spdlog::flush_on(spdlog::level::warn);
        }
        SKSE::Init(skse, {.log = false});
        if (!SKSE::GetTaskInterface() || !SKSE::GetSerializationInterface() ||
            !SKSE::GetPapyrusInterface() || !SKSE::GetMessagingInterface()) return false;
        if (!Runtime::get().configure()) return false;
        const auto* serial = SKSE::GetSerializationInterface();
        serial->SetUniqueID(serializationID);
        serial->SetSaveCallback(+[](SKSE::SerializationInterface* s) { Runtime::get().save(s); });
        serial->SetLoadCallback(+[](SKSE::SerializationInterface* s) { Runtime::get().load(s); });
        serial->SetRevertCallback(+[](SKSE::SerializationInterface*) { Runtime::get().revert(); });
        SKSE::log::info("Earn Your Shape {} loaded for runtime {}", LP_VERSION_TEXT, skse->RuntimeVersion().string());
        const bool registered = SKSE::GetPapyrusInterface()->Register(lp::registerPapyrus) &&
            SKSE::GetMessagingInterface()->RegisterListener(message);
        if (registered) readbackRuntime.store(&Runtime::get());
        return registered;
    } catch (const std::exception& e) {
        SKSE::log::error("Plugin initialization failed: {}", e.what());
        return false;
    }
}
