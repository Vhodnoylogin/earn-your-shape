#include "adapters/survival-mode/SurvivalMode.hpp"
#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {
DeferredCommand Runtime::Impl::boundary(double day, ActorId id, std::optional<SurvivalSample> observation) {
    DeferredCommand command;
    command.day = day;
    command.rules = config->settings.rules;
    command.nutrition = config->settings.nutrition;
    menu.balance.apply(command.rules, command.nutrition, id == playerID);
    if (observation) command.sample = *observation;
    else {
        if (id == playerID) playerSurvival = survivalSample();
        command.sample = id == playerID ? playerSurvival : SurvivalSample{};
    }
    return command;
}

void Runtime::Impl::observeMovementAvailability(ActorId id, RE::Actor* actor) {
    if (actor && actor->Is3DLoaded()) return;
    // Keep selected actors' physiological clocks, but never bridge a known
    // offscreen interval with their last loaded locomotion sample.
    if (const auto view = views.find(id); view != views.end()) view->second.movement.reset();
}

void Runtime::Impl::capture(RE::Actor* actor, double day, Clock::time_point now, bool forced) {
    if (actor) observeMovementAvailability(actor->GetFormID(), actor);
    clearExcluded(actor);
    // Do not advance beyond receipts still waiting for this actor. They keep
    // their original scalar clock sample even across a save or a midnight.
    if (actor && inbox.pendingFor(actor->GetFormID())) {
        if (const auto view = views.find(actor->GetFormID()); view != views.end())
            pauseIneligiblePendingActor(view->first, view->second, actor, day);
        return;
    }
    (void)observeOrigin(actor);
    auto* view = observeIdentity(actor, day);
    if (!view || !view->desired || !usable(actor)) return;
    const auto id = actor->GetFormID();
    const double interval = id == playerID || view->companion.value_or(false) ? config->settings.tickSeconds :
        std::max(config->settings.tickSeconds, config->settings.scheduling.npcIntervalSeconds);
    const auto seconds = std::chrono::duration<double>(now - view->observed).count();
    if (!forced && view->observed != Clock::time_point{} && seconds < interval) return;
    auto command = boundary(day, id);
    const auto position = actor->GetPosition();
    const auto* cell = actor->GetParentCell();
    // ActorState sits at different offsets across supported runtimes.
    const auto* actorState = actor->AsActorState();
    const auto cellId = cell ? cell->GetFormID() : 0;
    const MovementFrame frame{{position.x, position.y, position.z}, cellId, motionEpoch,
        actor->IsOnMount(), actorState->IsSwimming(), actorState->IsSprinting(),
        actor->IsSneaking(), actor->IsRunning(),
        actor->IsMoving(), actor->IsInMidair() || actor->IsInKillMove()};
    view->observed = now;
    const auto admitted = captureMovement(calculation, view->movement, id, frame, seconds, interval,
        config->settings, command, delay());
    if (admitted != MovementAdmission::retained) {
        if (admitted == MovementAdmission::movementRefused) ++refusedMovement;
        warnBackpressure();
        return;
    }
    project(id, *view, actor, command.sample);
}

bool Runtime::Impl::prepareActivity(RE::Actor* actor, std::string_view name, double units, double day,
    std::array<ActorCommand, 2>& commands, std::array<ProjectionRequest, 2>& projections, std::size_t& count) {
    if (!usable(actor) || eligibility(actor, false, *config) != ActorEligibility::active) return true;
    const auto it = config->settings.activities.find(name);
    if (it == config->settings.activities.end()) return true;
    auto* view = observeIdentity(actor, day);
    if (!view || !view->desired) return false; // bounded registration/resume backpressure
    const auto id = actor->GetFormID();
    auto command = boundary(day, id);
    command.kind = CommandKind::activity; command.units = units; command.activity = it->second;
    projections[count] = {id, actor, command.sample};
    commands[count++] = {id, std::move(command)};
    return true;
}

void Runtime::Impl::refreshPlayerSurvival(double day) {
    if (!refreshPlayerSurvivalAfterReceipts || inbox.pendingFor(playerID)) return;
    const auto state = calculation.state(playerID);
    if (!state || !state->active) {
        refreshPlayerSurvivalAfterReceipts = false;
        return;
    }
    const auto sample = survivalSample();
    if (!calculation.enqueue(playerID, boundary(day, playerID, sample), delay())) {
        warnBackpressure();
        return;
    }
    playerSurvival = sample;
    refreshPlayerSurvivalAfterReceipts = false;
}

void Runtime::Impl::drainObservations(std::size_t maximum, double budget, double day) {
    refreshPlayerSurvival(day);
    const auto started = milliseconds();
    for (std::size_t i = 0; i < maximum && !inbox.empty() && milliseconds()-started < budget; ++i) {
        // One receipt can address at most two participants. Fixed stack
        // storage avoids two temporary heap buffers in the game-task pump.
        std::array<ProjectionRequest, 2> projections;
        std::size_t count{};
        const bool consumed = inbox.consumeFront([&](const Observation& receipt) {
            const auto capturedDay = receipt.day < 0 ? day : std::min(day, receipt.day);
            std::array<ActorCommand, 2> commands;
            std::optional<DeferredCommand> currentSurvival;
            if (receipt.kind == ObservationKind::hit) {
                if (receipt.target && receipt.target != receipt.actor && receipt.blocked &&
                    acceptOrigin(receipt.targetOrigin, RE::TESForm::LookupByID<RE::Actor>(receipt.target)) &&
                    !prepareActivity(RE::TESForm::LookupByID<RE::Actor>(receipt.target), "block", 1, capturedDay,
                        commands, projections, count)) return false;
                if (receipt.actor && receipt.target != receipt.actor &&
                    acceptOrigin(receipt.actorOrigin, RE::TESForm::LookupByID<RE::Actor>(receipt.actor))) {
                    const auto* weapon = RE::TESForm::LookupByID<RE::TESObjectWEAP>(receipt.source);
                    const auto name = combatActivity(weapon && weapon->IsRanged(), weapon && weapon->IsMelee(),
                        receipt.source == 0, receipt.power, receipt.bash);
                    if (!name.empty() && !prepareActivity(RE::TESForm::LookupByID<RE::Actor>(receipt.actor), name,
                        1, capturedDay, commands, projections, count)) return false;
                }
            } else if (receipt.kind == ObservationKind::fastTravel) {
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (!player || !player->Is3DLoaded()) return false;
                const auto state = calculation.state(playerID);
                if (!state || !state->active || capturedDay <= state->tailDay ||
                    !acceptOrigin(receipt.actorOrigin, player)) return true;
                auto command = boundary(capturedDay, playerID);
                command.kind = CommandKind::fastTravel;
                const auto trip = config->settings.journey(
                    std::min(receipt.units, capturedDay - state->tailDay), *receipt.travel);
                command.units = trip.days;
                command.travel = trip.policy;
                command.activity = trip.walk;
                projections[count] = {playerID, player, command.sample};
                commands[count++] = {playerID, std::move(command)};
            } else if (receipt.kind == ObservationKind::activity) {
                // Explicit integrations report completed actions, including a
                // craft in a paused menu. They never synthesize movement time.
                if (acceptOrigin(receipt.actorOrigin, RE::TESForm::LookupByID<RE::Actor>(receipt.actor)) &&
                    !prepareActivity(RE::TESForm::LookupByID<RE::Actor>(receipt.actor), receipt.activity,
                    receipt.units, capturedDay, commands, projections, count)) return false;
            } else {
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(receipt.actor);
                const auto* food = RE::TESForm::LookupByID<RE::AlchemyItem>(receipt.source);
                if (!acceptOrigin(receipt.actorOrigin, actor) || !usable(actor) || eligibility(actor, false, *config) != ActorEligibility::active ||
                    !food || !food->IsFood() || food->IsPoison()) return true;
                auto* view = observeIdentity(actor, capturedDay);
                if (!view || !view->desired) return false;
                if (receipt.actor == playerID)
                    currentSurvival = boundary(day, playerID, survivalSample());
                auto command = currentSurvival ? *currentSurvival : boundary(capturedDay, receipt.actor, SurvivalSample{});
                command.day = capturedDay;
                if (!inbox.prepareFood(command))
                    throw std::logic_error("Invalid food observation");
                // The receipt pins file rules. Balance cannot change until the inbox drains.
                menu.balance.applyFood(command.nutrition);
                if (nutritionSource(command.nutrition, command.sample) == NutritionSource::standalone) {
                    // Skyrim.esm ITMPotionUse is a drink hint only on food records.
                    const auto* sound = food->data.consumptionSound;
                    command.units = automaticPortion(command.nutrition, food->GetWeight(),
                        sound && sound->GetFormID() == 0x000B6435);
                }
                projections[count] = {receipt.actor, actor, command.sample};
                commands[count++] = {receipt.actor, std::move(command)};
            }
            const bool refreshInBatch = currentSurvival &&
                inbox.canRefreshFoodSurvival(commands.front().command, *currentSurvival);
            auto commandCount = count;
            if (refreshInBatch) commands[commandCount++] = {playerID, *currentSurvival};
            // Keep the two sides of a hit, or a meal and its provider
            // refresh, together when the numerical queue is full.
            if (!calculation.enqueueBatch(std::span{commands}.first(commandCount), delay())) {
                warnBackpressure();
                return false;
            }
            if (receipt.kind == ObservationKind::fastTravel) {
                const auto& trip = commands.front().command;
                SKSE::log::info("Fast travel admitted: hours={} walking={} inactivity={}%",
                    trip.units * 24, trip.travel.onFoot, trip.travel.inactivityPercent);
            }
            if (currentSurvival) {
                const auto& admitted = commands.front().command;
                lastPlayerMeal = {lastPlayerMeal.count + 1, receipt.source, admitted.day, admitted.sample};
                playerSurvival = currentSurvival->sample;
                projections.front().sample = playerSurvival;
                if (refreshInBatch) refreshPlayerSurvivalAfterReceipts = false;
                else if (admitted.sample != playerSurvival) refreshPlayerSurvivalAfterReceipts = true;
            }
            return true;
        });
        if (!consumed) break; // retain original FIFO head, timestamp and participants
        // Numerical admission has committed and the receipt is acknowledged.
        // Projection allocation failure must not replay physiological actions.
        for (const auto& request : std::span{projections}.first(count))
            project(request.id, views.at(request.id), request.actor, request.sample);
    }
    refreshPlayerSurvival(day);
}

} // namespace lp
