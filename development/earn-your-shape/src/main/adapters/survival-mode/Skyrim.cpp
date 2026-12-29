#include "adapters/survival-mode/SurvivalMode.hpp"
#include <RE/Skyrim.h>

namespace lp {
SurvivalSample survivalSample()
{
    auto* handler = RE::TESDataHandler::GetSingleton();
    const auto* provider = handler ? handler->LookupModByName(survival::plugin) : nullptr;
    if (!provider || provider->GetCompileIndex() == 0xFF) return {};
    return survival::sample([handler](RE::FormID id, std::string_view editorID) -> std::optional<float> {
        const auto* result = handler->LookupForm<RE::TESGlobal>(id, survival::plugin);
        const auto* actual = result ? result->GetFormEditorID() : nullptr;
        if (!actual || editorID != actual) return {};
        return result->value;
    });
}
} // namespace lp
