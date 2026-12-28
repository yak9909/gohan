#include "game/unlock_catalog.hpp"
#include "game/unlock_machine_boat_owner.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::unlock_catalog {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// 持ち物領域の直後の入手登録欄。186語のビット対応は品番の下位15ビットから0x2000を引いた値。
constexpr Address CatalogOffset = 0x6C20;
static_assert(CatalogOffset + sizeof(Words) <= sizeof(AcnlPlayerSave));
static_assert(sizeof(Words) == 744);
// 品種の表、ビット位置計算、通常の入手時の登録経路、本人の取得を照合する。
// ゲームのコードを書き換えず、登録欄への明示操作だけを提供する。
constexpr CodeCheck Checks[] = {
    {0x00871A24, 1860, 0x6702ECB4}, {0x005349DC, 32, 0x1C3A343E},
    {0x0076855C, 36, 0x152DC9EE}, {0x0024AACC, 72, 0xA89C29D2},
    {0x006EEA70, 76, 0x73859B06}, {0x00652E24, 52, 0x019BCC24},
    {0x00656DF4, 52, 0x5BC76643}, {0x002BFCD4, 240, 0xDCDE2D5A},
    {Save_GetPlayerByOnlineSlot_addr, 64, 0xF26AD67B}, {vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD},
};
bool ready = false;

template<class T> bool Load(Address a, T &out) {
    if (!memory::Readable(a, sizeof(T))) return false;
    __dmb();
    std::memcpy(&out, reinterpret_cast<const void *>(a), sizeof(T));
    return true;
}
bool Writable(Address a) {
    MemInfo area; PageInfo page;
    return !(a & 3) && R_SUCCEEDED(svcQueryMemory(&area, &page, a)) && area.state != MEMSTATE_FREE &&
        (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) && a >= area.base_addr &&
        a - area.base_addr < area.size && sizeof(Words) <= area.size - (a - area.base_addr);
}
Owner ReadOwner(save_unlock::Phase phase = save_unlock::Phase::Capture) {
    if (!ready) return {};
    const auto own = save_unlock::Current(phase);
    if (!own || !Writable(own.save + CatalogOffset)) return {};
    return {own.garden, own.save, own.scene, own.actor, own.net, own.playerId, own.townId, own.slot};
}
struct NativeAccess {
    Owner capture() const { return ReadOwner(save_unlock::Phase::Commit); }
    bool read(const Owner &owner, unsigned index, std::uint32_t &value) const {
        return index < WordCount && Load(owner.save + CatalogOffset + index * sizeof(value), value);
    }
    bool write(const Owner &owner, unsigned index, std::uint32_t value) const {
        if (index >= WordCount || !Masks[index]) return false;
        std::memcpy(reinterpret_cast<void *>(owner.save + CatalogOffset + index * sizeof(value)), &value, sizeof(value));
        __dmb();
        return true;
    }
};
} // namespace
bool Wire() { return ready = save_unlock::VerifyOwner() && VerifyNative(Checks); }
void Shutdown() { ready = false; }
Owner Capture() { return ReadOwner(); }
Result Unlock(const Owner &selected) {
    if (!ready) return Result::Unsupported;
    // メニューの操作を処理するゲームフレーム内だけで実行。通常のセーブが検査値を更新する。
    return UnlockWith(selected, NativeAccess{});
}
} // namespace gohan::game::unlock_catalog
