#pragma once
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <memory>
#include <optional>

namespace lp {
struct ReadbackV1;
// Engine adapter. All observation/application runs in SKSE game tasks; the
// numerical owner contains no engine objects and has its own worker lifetime.
class Runtime final : public RE::BSTEventSink<RE::TESHitEvent>, public RE::BSTEventSink<RE::TESEquipEvent>,
    public RE::BSTEventSink<RE::TESSwitchRaceCompleteEvent>,
    public RE::BSTEventSink<RE::PositionPlayerEvent>, public RE::BSTEventSink<RE::TESFastTravelEndEvent> {
public:
    static Runtime& get();
    bool configure();
    void connect();
    void startTimer();
    void suspend();
    void beginSession(bool fresh = false);
    void revert();
    void save(SKSE::SerializationInterface* serial);
    void load(SKSE::SerializationInterface* serial);
    bool submit(std::string name, double units, RE::FormID actor = 0x14);
    float condition(std::int32_t index, RE::FormID actor = 0x14);
    float nutritionReserve(RE::FormID actor = 0x14);
    std::string nutritionStatus(RE::FormID actor = 0x14);
    std::vector<int> balancePage() const;
    bool queueBalance(int index, int percent);
    std::vector<std::string> conditionPage() const;
    std::int32_t nutritionMode() const;
    std::int32_t actorScope() const;
    std::int32_t travelInactivityPercent() const;
    bool queueNutritionMode(std::optional<std::int32_t> choice, bool legacyRestore = false);
    bool queueActorScope(std::optional<std::int32_t> choice);
    bool queueTravelRate(std::optional<std::int32_t> percent);
    bool hasState(RE::FormID actor) const;
    bool isReady() const;
    bool copyReadback(RE::FormID actor, ReadbackV1& output) const;
    void queueReload();
    RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent*, RE::BSTEventSource<RE::TESHitEvent>*) override;
    RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent*, RE::BSTEventSource<RE::TESEquipEvent>*) override;
    RE::BSEventNotifyControl ProcessEvent(const RE::TESSwitchRaceCompleteEvent*, RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) override;
    RE::BSEventNotifyControl ProcessEvent(const RE::PositionPlayerEvent*, RE::BSTEventSource<RE::PositionPlayerEvent>*) override;
    RE::BSEventNotifyControl ProcessEvent(const RE::TESFastTravelEndEvent*, RE::BSTEventSource<RE::TESFastTravelEndEvent>*) override;
private:
    enum class MenuSetting { nutrition, actors, travel, balance };
    bool queueMenuChoice(MenuSetting setting, std::optional<std::int32_t> choice, bool legacyRestore, int index = -1);
    Runtime();
    ~Runtime();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace lp
