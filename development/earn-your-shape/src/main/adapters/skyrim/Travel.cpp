#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
namespace {
constexpr auto nextSink = RE::BSEventNotifyControl::kContinue;
}

void Runtime::Impl::observeDeparture(double day, bool isPaused) {
    if (isPaused) return;
    const auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || !eligible(cachedOrigin(playerID))) {
        travel = {};
        return;
    }
    travel.observe(day, player->IsOnMount());
}

RE::BSEventNotifyControl Runtime::ProcessEvent(const RE::PositionPlayerEvent* event,
    RE::BSTEventSource<RE::PositionPlayerEvent>*) {
    if (!event || !impl_->ready) return nextSink;
    const auto epoch = impl_->generation.load();
    using Phase = RE::PositionPlayerEvent::EVENT_TYPE;
    if (event->type == Phase::kPre) {
        // This synchronous player transition precedes automatic dismounts.
        // Keep only the mount bit and the VR travel witness, never a reference.
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return nextSink;
        const bool mounted = player->IsOnMount();
        bool marked{};
        if (REL::Module::IsVR()) {
            const auto* vr = player->GetVRPlayerRuntimeData();
            if (vr) {
                const auto& target = vr->queuedTargetLoc;
                marked = player->GetPlayerFlags().fastTraveling ||
                    (target.isValid && target.fastTravelMarker != 0 && target.fastTravelMarker != UINT32_MAX);
            }
        }
        std::scoped_lock lock(impl_->mutex);
        if (impl_->ready && epoch == impl_->generation) impl_->travel.positionStart(marked, mounted);
    } else if (REL::Module::IsVR() && (event->type == Phase::kPost || event->type == Phase::kFinish)) {
        std::scoped_lock lock(impl_->mutex);
        if (impl_->ready && epoch == impl_->generation) impl_->travel.positionEnd();
    }
    return nextSink;
}

RE::BSEventNotifyControl Runtime::ProcessEvent(const RE::TESFastTravelEndEvent* event,
    RE::BSTEventSource<RE::TESFastTravelEndEvent>*) {
    if (!event || !impl_->ready) return nextSink;
    const auto epoch = impl_->generation.load();
    std::scoped_lock lock(impl_->mutex);
    if (impl_->ready && epoch == impl_->generation) impl_->travel.nativeEnd(event->fastTravelEndHours);
    return nextSink;
}

bool Runtime::Impl::admitTravel(double day, bool isPaused) {
    const auto state = calculation.state(playerID);
    if (!state || !state->active || !eligible(cachedOrigin(playerID))) {
        travel = {};
        return true;
    }
    const auto* player = RE::PlayerCharacter::GetSingleton();
    const auto trip = travel.arrival(day, state->tailDay, !player || player->IsOnMount());
    if (!trip) {
        if (isPaused) return false;
        travel = {};
        return true;
    }
    // Queue the arrival with hits and meals, including during an autosave.
    // Otherwise jumping straight to the numerical worker could strand an
    // earlier receipt behind a player clock already advanced to arrival.
    Observation receipt;
    receipt.kind = ObservationKind::fastTravel;
    receipt.actor = playerID;
    receipt.actorOrigin = cachedOrigin(playerID);
    receipt.day = day;
    receipt.units = trip->days;
    receipt.travel = TravelPolicy{config->settings.travelInactivityPercent, trip->onFoot};
    if (!inbox.push(std::move(receipt))) {
        warnBackpressure();
        return false;
    }
    travel = {};
    ++motionEpoch;
    return true;
}
} // namespace lp
