#include "papyrus/Bindings.hpp"
#include "adapters/skyrim/Runtime.hpp"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

namespace lp {
bool registerPapyrus(RE::BSScript::IVirtualMachine* vm) {
    vm->RegisterFunction("SubmitActivity", "LivingPhysique", +[](RE::StaticFunctionTag*, std::string name, float units) {
        return Runtime::get().submit(std::move(name), units);
    });
    vm->RegisterFunction("GetBalancePage", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().balancePage();
    });
    vm->RegisterFunction("SetBalance", "LivingPhysique", +[](RE::StaticFunctionTag*, int index, int percent) {
        return Runtime::get().queueBalance(index, percent);
    });
    vm->RegisterFunction("GetConditionPage", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().conditionPage();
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
    vm->RegisterFunction("GetTravelInactivityPercent", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().travelInactivityPercent();
    });
    vm->RegisterFunction("SetTravelInactivityPercent", "LivingPhysique", +[](RE::StaticFunctionTag*, std::int32_t percent) {
        return Runtime::get().queueTravelRate(percent);
    });
    vm->RegisterFunction("ResetTravelInactivityPercent", "LivingPhysique", +[](RE::StaticFunctionTag*) {
        return Runtime::get().queueTravelRate(std::nullopt);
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
} // namespace lp
