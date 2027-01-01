#include "game/backup_native.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::backup {
namespace {
// ベストフレンドのファイルの、持ち主の枠・読込済みの旗・中身。Job は、ゲームが読む時と書く時に使う作業の記述。
constexpr std::uintptr_t FriendSlot = 0x0097C020, FriendReady = 0x0097C02C, FriendData = 0x0097C030, FriendBusy = 0x0097C044, Job = 0x00AF1850;
constexpr std::uintptr_t JobInit = 0x005CC678, JobStart = 0x003046C0, FriendSum = 0x0071C8E0;
constexpr unsigned JobKind = 8, JobState = 44, JobEnded = 48, Running = 1, Succeeded = 2;
constexpr std::uint32_t WriteFriends = 0x5000; // 保存の種類 10。書いて、そのまま確定する
constexpr CodeCheck Checks[] = {{JobInit, 16, 0xFE0387F2}, {JobStart, 16, 0x39DF2966}, {FriendSum, 16, 0x4F06B5A9},
                                {0x007CA5D0, 16, 0x7CD6AD24}, {0x007CA62C, 16, 0x1BA0E09B}, {0x007CA4CC, 16, 0x8005ACF4}};
template <class T> T &At(std::uintptr_t address) { return *reinterpret_cast<T *>(address); }
std::uint32_t Sum(const void *data) { return reinterpret_cast<std::uint32_t (*)(const void *)>(FriendSum)(data); }
unsigned waited = 0;
constexpr std::uintptr_t SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
static_assert(sizeof(generated::AcnlPlayerSave) == ResidentBytes && offsetof(generated::AcnlGardenSavePrefix, players) == FirstResident);
bool Writable(std::uintptr_t address, std::uint32_t bytes) {
    MemInfo area; PageInfo page;
    constexpr auto need = MEMPERM_READ | MEMPERM_WRITE;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE && (area.perm & need) == need &&
           address >= area.base_addr && address - area.base_addr <= area.size && bytes <= area.size - (address - area.base_addr);
}
} // namespace
bool LiveSource::Read(std::uint32_t offset, void *out, std::uint32_t bytes) {
    if (!garden_ || offset > GardenBytes || bytes > GardenBytes - offset || !memory::Readable(garden_ + offset, bytes)) return false;
    std::memcpy(out, reinterpret_cast<const void *>(garden_ + offset), bytes);
    return true;
}
bool Wire() { return save_unlock::VerifyOwner() && VerifyNative(Checks); }
bool SaveIdle() {
    for (const auto at : {SaveThread, SaveIoOffset, SaveIoSize})
        if (!memory::Readable(at, 4) || At<std::uint32_t>(at)) return false;
    return true;
}
// 今の人の中身が読み込まれていて、読み書きの途中でない時だけ、その場所を返す。
static std::uint8_t *Friends(const save_unlock::Owner &owner) {
    const auto data = At<std::uint32_t>(FriendData);
    if (At<std::uint8_t>(FriendReady) != 1 || At<std::uint8_t>(FriendBusy) || At<std::uint32_t>(FriendSlot) != owner.slot || At<std::uint32_t>(Job + JobState) == Running ||
        !memory::IsHeapPointer(data) || !Writable(data, FriendBytes)) return nullptr;
    return reinterpret_cast<std::uint8_t *>(data);
}
bool ReadFriends(const save_unlock::Owner &owner, Bytes &payload) {
    const auto *data = Friends(owner);
    if (!data) return false;
    payload = FriendPayload(owner.playerId, owner.townId, {data, FriendBytes});
    const auto sum = Sum(data); // 読んだ後に変わっていれば、先頭の検査値は古い
    std::memcpy(payload.data() + FriendOwnerBytes, &sum, sizeof(sum));
    return true;
}
bool SumFriends(const save_unlock::Owner &owner, std::uint32_t &sum) {
    const auto *data = Friends(owner);
    if (!data) return false;
    sum = Sum(data);
    return true;
}
Result CheckFriends(const save_unlock::Owner &owner, const Bytes &payload) {
    if (!FriendOwned(payload, owner.playerId, owner.townId)) return Result::Unsupported;
    std::uint32_t sum;
    std::memcpy(&sum, payload.data() + FriendOwnerBytes, sizeof(sum));
    return Sum(payload.data() + FriendOwnerBytes) == sum ? Result::Ok : Result::Failed;
}
Result StartFriends(const save_unlock::Owner &owner, const Bytes &payload, save_unlock::Refusal &why) {
    if (save_unlock::Current(save_unlock::Phase::Commit, &why) != owner) {
        if (why == save_unlock::Refusal::None) why = save_unlock::Refusal::Person;
        return Result::NotReady;
    }
    if (const auto result = CheckFriends(owner, payload); result != Result::Ok) return result;
    auto *data = Friends(owner);
    if (!data) return Result::Failed;
    std::memcpy(data, payload.data() + FriendOwnerBytes, FriendBytes);
    reinterpret_cast<int (*)(std::uintptr_t)>(JobInit)(Job);
    At<std::uint32_t>(Job + JobKind) = WriteFriends;
    At<std::uint32_t>(Job + JobKind + 4) = 0;
    waited = 0;
    return Result::Ok;
}
Writing StepFriends() {
    const auto state = At<std::uint32_t>(Job + JobState);
    if (!state) { // ほかの読み書きの間は始まらない。次のフレームにまた頼む
        if (++waited > 600) return Writing::Failed;
        reinterpret_cast<int (*)(std::uintptr_t)>(JobStart)(Job);
        return Writing::Busy;
    }
    if (!At<std::uint8_t>(Job + JobEnded)) return Writing::Busy;
    return state == Succeeded ? Writing::Done : Writing::Failed;
}
Result Restore(const save_unlock::Owner &owner, Kind kind, unsigned index, const Bytes &payload, save_unlock::Refusal &why) {
    if (save_unlock::Current(save_unlock::Phase::Commit, &why) != owner) {
        if (why == save_unlock::Refusal::None) why = save_unlock::Refusal::Person;
        return Result::NotReady;
    }
    LiveSource live(owner);
    std::array<std::uint8_t, 4> scratch;
    std::vector<Edit> edits;
    if (!Plan(live, kind, owner.slot, index, payload, scratch, edits)) return Result::Failed;
    for (const auto &edit : edits) if (!Writable(owner.garden + edit.offset, edit.data.size())) return Result::Failed;
    for (const auto &edit : edits) std::memcpy(reinterpret_cast<void *>(owner.garden + edit.offset), edit.data.data(), edit.data.size());
    for (const auto &edit : edits)
        if (std::memcmp(reinterpret_cast<const void *>(owner.garden + edit.offset), edit.data.data(), edit.data.size())) return Result::Failed;
    return Result::Ok;
}
} // namespace gohan::game::backup
