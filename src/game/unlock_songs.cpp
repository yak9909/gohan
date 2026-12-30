#include "game/unlock_songs.hpp"
#include "game/unlock_machine_boat_owner.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::unlock_songs {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// セーブの住人開始点からの相対位置。カテゴリ47の登録状態91ビット。
constexpr Address SongsOffset = 0x8F9C;
constexpr CodeCheck Checks[] = {
    // 純正の2つの曲選択経路と住人初期化の登録欄。
    {0x0018A39C, 52, 0x9112AA63}, {0x004E0F84, 56, 0x67894F8F}, {0x006BD06C, 20, 0x510728F5},
    // 曲IDのカテゴリ内索引、アイテムレコード取得、カテゴリ範囲の表。
    {0x002FF9CC, 60, 0x42896583}, {0x00535188, 56, 0x2190A5C0}, {0x005349DC, 32, 0x1C3A343E},
    {0x00871C58, 12, 0xF6BE69E9},
    // 本人セーブの取得と村内の住人の並び。
    {Save_GetPlayerByOnlineSlot_addr, 80, 0xBA8D0C53}, {Save_GetCurrentPlayer_addr, 32, 0x1DE4E47E},
    {vc_PLAYER_2_PPOFFSET_addr, 64, 0x95576BBD}, {0x002FAF48, 28, 0x569C7A45}, {0x002FB8AC, 32, 0x3D499056},
    {0x002FB920, 56, 0x8B222736}, {0x006F7A14, 20, 0x3C6A4B8F},
};
static_assert(sizeof(Flags) == 12 && SongsOffset % alignof(std::uint32_t) == 0);
static_assert(SongsOffset + sizeof(Flags) <= sizeof(AcnlPlayerSave));
static_assert(sizeof(AcnlPlayerSave) == 0xA480 && offsetof(AcnlGardenSavePrefix, players) == 0xA0);
bool ready = false;

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(T))) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(T));
    return true;
}
bool Writable(Address address) {
    MemInfo info;
    PageInfo page;
    return !(address & 3) && R_SUCCEEDED(svcQueryMemory(&info, &page, address)) &&
        info.state != MEMSTATE_FREE && (info.perm & MEMPERM_READ) && (info.perm & MEMPERM_WRITE) &&
        address >= info.base_addr && address - info.base_addr <= info.size &&
        sizeof(Flags) <= info.size - (address - info.base_addr);
}
Owner ReadOwner(save_unlock::Phase phase);
bool Write(const Owner &expected, const Flags &flags) {
    if (ReadOwner(save_unlock::Phase::Commit) != expected || !expected) return false;
    const auto address = expected.player + SongsOffset;
    if (!Writable(address)) return false;
    // 対象外の5ビットは、巻き戻しでも書き換えない。
    if ((flags[2] & ~Masks[2]) != (expected.flags[2] & ~Masks[2])) return false;
    std::memcpy(reinterpret_cast<void *>(address), &flags, sizeof(flags));
    __dmb();
    return true;
}
} // namespace

bool Wire() { return ready = save_unlock::VerifyOwner() && VerifyNative(Checks); }
void Shutdown() { ready = false; }

namespace {
Owner ReadOwner(save_unlock::Phase phase) {
    if (!ready) return {};
    const auto own = save_unlock::Current(phase);
    if (!own) return {};
    Owner current{own.garden, own.save, own.net, own.scene, own.actor, own.slot, own.playerId, own.townId};
    const auto address = own.save + SongsOffset;
    if (!Load(address, current.flags) || !Writable(address) || save_unlock::Current(phase) != own) return {};
    Flags flags{};
    if (!Load(address, flags) || flags != current.flags) return {};
    return current;
}
} // namespace
Owner Capture() { return ReadOwner(save_unlock::Phase::Capture); }
Result SetAll(const Owner &confirmed, bool registered) {
    if (!ready) return Result::Unsupported;
    // 純正のメニューを閉じたゲームのフレームから、決定を受けた時だけ実行する。
    // 通常セーブがこの範囲を保存する。強制セーブもアイテムの変更も行わない。
    return ApplyWith(confirmed, registered, {[] { return ReadOwner(save_unlock::Phase::Commit); }, Write});
}
} // namespace gohan::game::unlock_songs
