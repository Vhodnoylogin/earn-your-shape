#pragma once
#include "adapters/skyrim/Runtime.hpp"
#include "mcm/MenuChoices.hpp"
#include "fitness/Activity.hpp"
#include "actors/ActorEligibility.hpp"
#include "scheduling/MorphQueue.hpp"
#include "scheduling/MovementAdmission.hpp"
#include "scheduling/Observation.hpp"
#include "papyrus/PapyrusActivity.hpp"
#include "adapters/skyrim/Readback.hpp"
#include "common/SessionClock.hpp"
#include "adapters/skyrim/VRStartup.hpp"
#include "adapters/skyrim/TravelCapture.hpp"
#include "adapters/racemenu/Skee.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <new>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>
#include <unordered_set>

namespace lp {
using Clock = std::chrono::steady_clock;
inline constexpr ActorId playerID = playerActorId;
bool paused();
bool biological(RE::Actor* actor);
bool usable(RE::Actor* actor);
ActorEligibility eligibility(RE::Actor* actor, bool trackedHuman, const Configuration& config);
ActorEligibility unresolvedEligibility(const Settings& settings, ActorId id,
    std::optional<bool> lastObservedCompanion, bool admissionActive);
ServiceClass appearanceService(ActorId id, std::optional<bool> companion) noexcept;
double gameDay();
double milliseconds();
struct Runtime::Impl {
    struct View {
        std::uint32_t handle{}, baseId{};
        std::optional<bool> companion;
        bool desired{}, force{true};
        MovementCapture movement;
        const RE::NiAVObject* root{}; // comparison token only, game thread
        const RE::NiAVObject* clearedRoot{};
        std::string profile;
        std::uint64_t appliedRevision{};
        std::uint64_t projectionToken{};
        std::uint64_t resultToken{};
        bool projectedNutrition{};
        ObservationOrigin receiptOrigin{}; // Safe game-task witness; callback threads only copy/invalidate it.
        Clock::time_point observed{}, applied{};
    };
    struct OpaqueRecord { std::uint32_t type{}, version{}; std::vector<std::uint8_t> bytes; };
    struct PlayerMealReadback {
        std::uint64_t count{};
        RE::FormID source{};
        double day{};
        SurvivalSample sample;
    };
    mutable std::mutex mutex;
    std::shared_ptr<const Configuration> fileConfig;
    std::shared_ptr<const Configuration> config;
    MenuChoices menu;
    Deferred calculation{DeferredOptions{.reservePlayer = true, .reserveMovement = true}};
    Skee skee;
    MorphQueue applications{maxOrdinaryActors + 1};
    std::vector<DeferredResult> pendingPublication;
    std::size_t publicationCursor{};
    ObservationInbox inbox;
    std::unordered_map<ActorId, View> views;
    std::vector<ActorId> tracked; // bounded fair reconciliation; includes unloaded actors
    std::size_t trackedCursor{}, highCursor{};
    std::set<ActorId> companions;
    ActorId companionCursor{};
    std::optional<DeferredCheckpoint> loaded;
    std::vector<OpaqueRecord> loadedRecords;
    struct VRMenus final : RE::BSTEventSink<RE::MenuOpenCloseEvent> {
        VRStartup startup;
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent*,
            RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override;
    } vrMenus;
    bool tryInitialVRWorld(std::uint64_t epoch);
    std::atomic<bool> ready{}, starting{}, pending{}, timerStarted{};
    std::atomic<std::uint64_t> generation{};
    std::jthread timer;
    bool corrupt{}, runtimeFault{};
    std::uint64_t configToken{1};
    std::uint64_t nextProjectionToken{};
    std::uint64_t motionEpoch{};
    bool wasPaused{};
    SurvivalSample playerSurvival;
    PlayerMealReadback lastPlayerMeal;
    bool refreshPlayerSurvivalAfterReceipts{};
    std::uint64_t backpressure{};
    std::uint64_t refusedMovement{};
    std::uint64_t unknownOriginRejections{}, staleOriginRejections{};
    Clock::time_point lastOriginWarning{};
    std::set<std::string_view> reportedActivityOutcomes;
    SessionClock sessionClock;
    TravelCapture travel;
    void observeDeparture(double day, bool isPaused);
    bool admitTravel(double day, bool isPaused);
    Clock::time_point lastCapture{}, lastApplication{}, lastWarning{};
    struct ProjectionRequest { ActorId id{}; RE::Actor* actor{}; SurvivalSample sample; };
    std::chrono::milliseconds delay() const;
    DeferredCommand boundary(double day, ActorId id, std::optional<SurvivalSample> observation = std::nullopt);
    bool selectedActor(RE::Actor* actor) const;
    void rejectOrigin(const ObservationOrigin& origin);
    void invalidateOrigins(ActorId id);
    ObservationOrigin cachedOrigin(ActorId id) const;
    bool stampOrigins(Observation& receipt);
    // Existing SKSE game-task collection only. No actor/race/selection queries
    // are added to an engine event or Papyrus callback.
    ObservationOrigin observeOrigin(RE::Actor* actor);
    bool acceptOrigin(const ObservationOrigin& captured, RE::Actor* actor);
    void warnBackpressure();
    void observeRole(ActorId id, View& view, bool companion);
    void requestClear(ActorId id);
    void publishResults(std::size_t maximum);
    void invalidate(bool discard);
    void transition(ActorId id, View& view, ActorEligibility policy, double day);
    void pauseIneligiblePendingActor(ActorId id, View& view, RE::Actor* actor, double day);
    bool canTrackNewActor(ActorId id) const;
    View* observeIdentity(RE::Actor* actor, double day);
    void clearExcluded(RE::Actor* actor);
    void project(ActorId id, View& view, RE::Actor* actor, SurvivalSample sample);
    void observeMovementAvailability(ActorId id, RE::Actor* actor);
    void sampleCompanions(double day, Clock::time_point now, double passBudget);
    void reconcileTracked(double day, Clock::time_point now, double passBudget);
    void forgetTracked(std::size_t index);
    void discoverActors(double day, Clock::time_point now, double passBudget);
    void capture(RE::Actor* actor, double day, Clock::time_point now, bool forced = false);
    bool prepareActivity(RE::Actor* actor, std::string_view name, double units, double day,
        std::array<ActorCommand, 2>& commands, std::array<ProjectionRequest, 2>& projections, std::size_t& count);
    void refreshPlayerSurvival(double day);
    void drainObservations(std::size_t maximum, double budget, double day);
    ApplyDisposition apply(const ApplyRequest& request);
    void startSession();
    // Called with mutex held by the existing configuration owner.
    bool replaceConfiguration(std::shared_ptr<const Configuration> candidate);
    void tick(std::uint64_t epoch, Clock::time_point queued);
};
} // namespace lp
