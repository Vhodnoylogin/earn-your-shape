#include "serialization/State.hpp"
#include "adapters/skyrim/RuntimeImpl.hpp"

namespace lp {

namespace {
constexpr std::uint32_t balanceRecord = 0x4142504C; // LPBA
constexpr std::uint32_t legacyRecord = 0x5453504C; // LPST
constexpr std::uint32_t actorRecord = 0x5341504C; // LPAS
static_assert(actorScopeRecordId != actorRecord);
constexpr std::uint32_t inboxRecord = 0x4E49504C; // LPIN
constexpr std::uint32_t clockRecord = 0x4B43504C; // LPCK
constexpr std::uint32_t invalidRecord = 0x5252504C; // LPRR
constexpr std::size_t maximumRecord = 32 * 1024 * 1024;
} // namespace
void Runtime::save(SKSE::SerializationInterface* serial) {
    std::scoped_lock lock(impl_->mutex);
    try {
        if (impl_->corrupt && !impl_->runtimeFault) {
            for (const auto& record : impl_->loadedRecords)
                if (serial->OpenRecord(record.type, record.version) && !record.bytes.empty())
                    serial->WriteRecordData(record.bytes.data(), static_cast<std::uint32_t>(record.bytes.size()));
            serial->OpenRecord(invalidRecord, 1); return;
        }
        if (impl_->ready) {
            const auto day = impl_->sessionClock.observe(gameDay());
            if (day && impl_->travel.pending() && !impl_->admitTravel(*day, false))
                SKSE::log::warn("Fast travel still waiting for ordered admission at save");
        }
        const auto bytes = encodeDeferred(impl_->loaded ? *impl_->loaded : impl_->calculation.snapshot());
        bool failed = !serial->OpenRecord(actorRecord, 1) ||
            !serial->WriteRecordData(bytes.data(), static_cast<std::uint32_t>(bytes.size()));
        if (failed)
            SKSE::log::error("Could not write deferred actor co-save");
        if (!impl_->inbox.stampUnassigned(impl_->sessionClock.day())) throw std::runtime_error("Invalid observation clock at save");
        const auto receipts = impl_->inbox.snapshot();
        const auto inboxBytes = encodeObservations(receipts);
        if (!serial->OpenRecord(inboxRecord, observationVersion(receipts)) ||
            !serial->WriteRecordData(inboxBytes.data(), static_cast<std::uint32_t>(inboxBytes.size()))) {
            failed = true;
            SKSE::log::error("Could not write pending observations");
        }
        const auto offset = impl_->sessionClock.offset();
        if (offset > 0 && (!serial->OpenRecord(clockRecord, 1) || !serial->WriteRecordData(&offset, sizeof(offset))))
            failed = true;
        if (const auto value = impl_->menu.nutrition.recordValue(); value &&
            (!serial->OpenRecord(nutritionModeRecordId, nutritionModeRecordVersion) ||
             !serial->WriteRecordData(&*value, sizeof(*value)))) failed = true;
        if (impl_->menu.scope) {
            const auto scope = static_cast<std::uint8_t>(*impl_->menu.scope);
            if (!serial->OpenRecord(actorScopeRecordId, actorScopeRecordVersion) ||
                !serial->WriteRecordData(&scope, sizeof(scope))) failed = true;
        }
        const auto balance = impl_->menu.balance.encode();
        if (!serial->OpenRecord(balanceRecord, 1) ||
            !serial->WriteRecordData(balance.data(), static_cast<std::uint32_t>(balance.size()))) failed = true;
        if (impl_->menu.travel && (!serial->OpenRecord(travelRecordId, travelRecordVersion) ||
            !serial->WriteRecordData(&*impl_->menu.travel, sizeof(std::uint8_t)))) failed = true;
        if (impl_->runtimeFault || failed) serial->OpenRecord(invalidRecord, 1);
    } catch (const std::exception& e) {
        serial->OpenRecord(invalidRecord, 1);
        SKSE::log::error("Co-save rejected: {}", e.what());
    }
}
void Runtime::load(SKSE::SerializationInterface* serial) {
    std::scoped_lock lock(impl_->mutex);
    impl_->invalidate(true);
    std::uint32_t type{}, version{}, length{};
    bool seen = false, seenInbox = false, seenClock = false, requiresInbox = false;
    std::size_t retained{};
    DeferredCheckpoint candidate;
    Balance balance;
    bool seenBalance{};
    NutritionSelection nutritionSelection;
    std::optional<ActorScope> actorScope;
    std::optional<std::uint8_t> travel;
    std::vector<Observation> receipts;
    while (serial->GetNextRecordInfo(type, version, length)) {
        if (type == invalidRecord) { impl_->corrupt = true; continue; }
        if (type != actorRecord && type != legacyRecord && type != inboxRecord && type != clockRecord &&
            type != nutritionModeRecordId && type != actorScopeRecordId && type != travelRecordId && type != balanceRecord) continue;
        if (length > maximumRecord || retained + length > maximumRecord + 1024*1024) { impl_->corrupt = true; continue; }
        std::vector<std::uint8_t> bytes(length);
        const bool read = serial->ReadRecordData(bytes.data(), length) == length;
        if (read) { impl_->loadedRecords.push_back({type, version, bytes}); retained += length; }
        if (type == balanceRecord) {
            if (!read || seenBalance || version != 1 || !balance.decode(bytes)) impl_->corrupt = true;
            seenBalance = true;
            continue;
        }
        if (type == travelRecordId) {
            if (!read || !readTravelSelection(travel, version, bytes)) impl_->corrupt = true;
            continue;
        }
        if (type == actorScopeRecordId) {
            if (!read || !readActorScope(actorScope, version, bytes)) impl_->corrupt = true;
            continue;
        }
        if (type == nutritionModeRecordId) {
            if (!nutritionSelection.needsLegacyRestore() || !read || !nutritionSelection.restore(version, bytes))
                impl_->corrupt = true;
            continue;
        }
        if (type == clockRecord) {
            double offset{};
            if (seenClock || !read || version != 1 || bytes.size() != sizeof(offset)) impl_->corrupt = true;
            else {
                std::memcpy(&offset, bytes.data(), sizeof(offset));
                if (!impl_->sessionClock.restoreOffset(offset)) impl_->corrupt = true;
            }
            seenClock = true; continue;
        }
        if (type == inboxRecord) {
            if (seenInbox || !read || version == 0 || !decodeObservations(bytes, receipts, version)) impl_->corrupt = true;
            seenInbox = true; continue;
        }
        if (seen || !read) { impl_->corrupt = true; continue; }
        seen = true;
        if (type == actorRecord) {
            if (version != 1 || !decodeDeferred(bytes, candidate)) impl_->corrupt = true;
            else requiresInbox = bytes.size() > 8 && bytes[4] >= 2;
        } else {
            State state;
            if ((version != 1 && version != 2) || (version == 1 && length != 176) ||
                (version == 2 && length != 192) || !decode(bytes, state)) impl_->corrupt = true;
            else { ActorCheckpoint actor; actor.id = playerID; actor.state = state; candidate.actors.push_back(actor); }
        }
    }
    if (((seenBalance || seenInbox || seenClock || actorScope || travel || !nutritionSelection.needsLegacyRestore()) && !seen) ||
        (requiresInbox && !seenInbox)) impl_->corrupt = true;
    if (impl_->corrupt) { SKSE::log::error("Invalid/duplicate/incomplete/unsupported co-save; simulation disabled"); return; }
    DeferredCheckpoint remapped;
    std::unordered_set<ActorId> identities;
    for (auto actor : candidate.actors) {
        RE::FormID id{}, baseId{};
        if (!serial->ResolveFormID(actor.id, id) ||
            (actor.baseId && !serial->ResolveFormID(actor.baseId, baseId))) continue;
        if (!id || !identities.insert(id).second) { impl_->corrupt = true; return; }
        actor.id = id; actor.baseId = baseId;
        remapped.actors.push_back(std::move(actor));
    }
    impl_->loaded = std::move(remapped);
    std::vector<Observation> remappedReceipts;
    for (auto receipt : receipts) {
        auto remap = [serial](std::uint32_t& id) { RE::FormID next{}; if (!id) return true;
            if (!serial->ResolveFormID(id, next)) return false; id = next; return id != 0; };
        if (remap(receipt.actor) && remap(receipt.target) && remap(receipt.source)) {
            remapOrigin(receipt.actorOrigin, remap); remapOrigin(receipt.targetOrigin, remap);
            remappedReceipts.push_back(std::move(receipt));
        }
    }
    const auto unknown = std::count_if(remappedReceipts.begin(), remappedReceipts.end(), [](const auto& receipt) {
        return receipt.actorOrigin.state == OriginState::unknown && receipt.targetOrigin.state == OriginState::unknown;
    });
    if (unknown) SKSE::log::warn("Restored {} raw receipts without observed form provenance; unknown participants cannot receive credit", unknown);
    if (!impl_->inbox.restore(remappedReceipts)) impl_->corrupt = true;
    else {
        impl_->menu.nutrition = nutritionSelection;
        impl_->menu.scope = actorScope;
        impl_->menu.balance = balance;
        impl_->menu.travel = travel;
    }
}
} // namespace lp
