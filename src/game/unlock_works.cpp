#include "game/unlock_works.hpp"
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <3ds.h>

namespace gohan::game::unlock_works {
namespace {
using namespace generated;
using Address = std::uintptr_t;
// 村セーブの建物領域 (+0x4BE80) の末尾、+0x44B0 から12バイト。
constexpr Address UnlockOffset = 0x50330;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned NetFlag = 0x132AD;
// 純正解放判定、建物領域の取得と番号対応表、候補一覧、村の基底・住人番号取得。
// 領域のチェックサムを作る純正処理も照合する（ここからは呼ばない）。
constexpr CodeCheck Checks[] = {
    {0x00758918, 52, 0x89DEEC51}, {0x005C9604, 52, 0x7186BA38},
    {0x00887CF9, 103, 0x5E22BBC8}, {0x006EDEE0, 152, 0x75F67D00},
    {0x002FAF48, 28, 0x569C7A45}, {vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD},
    {0x00758A54, 36, 0xC1EF1D6B},
};
bool ready = false;
static_assert(UnlockOffset + sizeof(Flags) <= sizeof(AcnlGardenSavePrefix));

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(T))) return false;
    out = *reinterpret_cast<const T *>(address);
    return true;
}
bool IdleSave() {
    std::uint32_t thread = 0, offset = 0, size = 0;
    return Load(SaveThread, thread) && Load(SaveIoOffset, offset) && Load(SaveIoSize, size) && !thread && !offset && !size;
}
bool Writable(Address address) {
    MemInfo area;
    PageInfo page;
    return !(address & 3) && R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
           (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) && address >= area.base_addr &&
           address - area.base_addr <= area.size && sizeof(Flags) <= area.size - (address - area.base_addr);
}
View Current() {
    if (!ready || !IdleSave()) return {};
    switch_watch::Sample s;
    // 自分の村で画面や部屋を移している間、既に候補一覧を開いた間は断る。
    if (!switch_watch::Read(s) || s[switch_watch::Room] != 0 || s[switch_watch::NextRoom] != 0xA5 ||
        s[switch_watch::Requested] != 0xFFFF || !s[switch_watch::Scene] || !s[switch_watch::Actor]) return {};
    Address manager = 0;
    if (!Load(g_NetGameMgrPtr_addr, manager) || !memory::IsHeapPointer(manager) ||
        !memory::Readable(manager + 0x13268, NetFlag - 0x13268 + 1) ||
        !clock::Offline() || !player::LocalActor() || !clock::MenuIdle()) return {};
    const auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    if (slot >= 4) return {};
    Address garden = 0;
    if (!Load(g_GardenSaveBasePtr_addr, garden) || !memory::IsHeapPointer(garden)) return {};
    const Address resident = garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave);
    if (reinterpret_cast<Address>(player::LocalSave()) != resident) return {};
    const Address field = garden + UnlockOffset;
    Address again = 0;
    if (!Writable(field) || !IdleSave() || !Load(g_GardenSaveBasePtr_addr, again) || again != garden) return {};
    return {reinterpret_cast<Flags *>(field), true};
}
} // namespace
bool Wire() { return ready = VerifyNative(Checks); }
void Shutdown() { ready = false; }
Result UnlockAll() {
    if (!ready) return Result::Unsupported;
    const View view = Current();
    if (!view.safe || !view.flags) return Result::NotReady;
    const auto reserved = view.flags->words[2] & ~Masks[2];
    const auto result = Apply(view);
    if (result != Result::Ok) return result;
    // 書き込んだ実メモリを読み直す。直前の値をコンパイラだけで比べない。
    __dmb();
    std::uint32_t words[3]{};
    for (unsigned i = 0; i < 3; ++i) {
        if (!Load(reinterpret_cast<Address>(view.flags) + i * sizeof(words[0]), words[i]) ||
            (words[i] & Masks[i]) != Masks[i]) return Result::Failed;
    }
    if ((words[2] & ~Masks[2]) != reserved) return Result::Failed;
    // セーブを呼ばない。候補一覧を次に開く時は純正判定で読み直され、通常のセーブ時に検査値が更新される。
    return Result::Ok;
}
} // namespace gohan::game::unlock_works
