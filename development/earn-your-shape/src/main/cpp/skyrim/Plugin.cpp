#include "living_physique/Runtime.hpp"
#include "living_physique/Readback.hpp"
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

bool registerPapyrus(RE::BSScript::IVirtualMachine* vm) {
    vm->RegisterFunction("SubmitActivity", "LivingPhysique", +[](RE::StaticFunctionTag*, std::string name, float units) {
        return Runtime::get().submit(std::move(name), units);
    });
    vm->RegisterFunction("GetCondition", "LivingPhysique", +[](RE::StaticFunctionTag*, std::int32_t region) {
        return Runtime::get().condition(region);
    });
    vm->RegisterFunction("GetNutritionReserve", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().nutritionReserve();
    });
    vm->RegisterFunction("GetNutritionSource", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().nutritionStatus();
    });
    vm->RegisterFunction("GetNutritionMode", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().nutritionMode();
    });
    vm->RegisterFunction("SetNutritionMode", "LivingPhysique", +[](RE::StaticFunctionTag*, std::int32_t choice) {
        return Runtime::get().queueNutritionMode(choice);
    });
    vm->RegisterFunction("ResetNutritionMode", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().queueNutritionMode(std::nullopt);
    });
    vm->RegisterFunction("GetActorScope", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().actorScope();
    });
    vm->RegisterFunction("SetActorScope", "LivingPhysique", +[](RE::StaticFunctionTag*, std::int32_t choice) {
        return Runtime::get().queueActorScope(choice);
    });
    vm->RegisterFunction("ResetActorScope", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().queueActorScope(std::nullopt);
    });
    vm->RegisterFunction("RestoreLegacyNutritionMode", "LivingPhysique", +[](RE::StaticFunctionTag*, std::int32_t choice) {
        (void)Runtime::get().queueNutritionMode(choice, true);
    });
    vm->RegisterFunction("SubmitActivityFor", "LivingPhysique", +[](RE::StaticFunctionTag*, RE::Actor* actor, std::string name, float units) {
        return Runtime::get().submit(std::move(name), units, actor ? actor->GetFormID() : 0);
    });
    vm->RegisterFunction("GetConditionFor", "LivingPhysique", +[](RE::StaticFunctionTag*, RE::Actor* actor, std::int32_t region) {
        return actor ? Runtime::get().condition(region, actor->GetFormID()) : 0.0F;
    });
    vm->RegisterFunction("GetNutritionReserveFor", "LivingPhysique", +[](RE::StaticFunctionTag*, RE::Actor* actor) {
        return actor ? Runtime::get().nutritionReserve(actor->GetFormID()) : 0.0F;
    });
    vm->RegisterFunction("GetNutritionSourceFor", "LivingPhysique", +[](RE::StaticFunctionTag*, RE::Actor* actor) {
        return actor ? Runtime::get().nutritionStatus(actor->GetFormID()) : std::string("off");
    });
    vm->RegisterFunction("HasStateFor", "LivingPhysique", +[](RE::StaticFunctionTag*, RE::Actor* actor) {
        return actor && Runtime::get().hasState(actor->GetFormID());
    });
    vm->RegisterFunction("IsReady", "LivingPhysique", +[](RE::StaticFunctionTag*) { return Runtime::get().isReady(); });
    vm->RegisterFunction("ReloadConfiguration", "LivingPhysique", +[](RE::StaticFunctionTag*) { Runtime::get().queueReload(); });
    return true;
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
        const bool registered = SKSE::GetPapyrusInterface()->Register(registerPapyrus) &&
            SKSE::GetMessagingInterface()->RegisterListener(message);
        if (registered) readbackRuntime.store(&Runtime::get());
        return registered;
    } catch (const std::exception& e) {
        SKSE::log::error("Plugin initialization failed: {}", e.what());
        return false;
    }
}
