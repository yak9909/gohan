#include "game/unlock_book.hpp"
#include "core/crc32.hpp"
#include "game/unlock_machine_boat_owner.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <cstring>

namespace gohan::game::unlock_book {
namespace {
using namespace generated;
using Address = std::uintptr_t;
constexpr Address BitOffset = 0x6C20 + FirstWord * sizeof(std::uint32_t);
constexpr Address SizeOffset = 0xA288;
// 捕獲サイズの生成に使われる、種別の基準値。海の幸の表は魚と共通で76番から。
constexpr Address Baselines[] = {0x862B3C + 0x3C, 0x86457C + 0x24, 0x86457C + 76 * 76 + 0x24};
constexpr unsigned Strides[] = {80, 76, 76};
constexpr CodeCheck Checks[] = {
    {0x00871BD4, 8, 0xDCE3E11E}, {0x00871BF8, 8, 0x4144707E}, {0x00871C04, 8, 0x6160D79D},
    {0x005349DC, 32, 0x1C3A343E}, {0x0024AACC, 72, 0xA89C29D2},
    {0x0076855C, 36, 0x152DC9EE}, {0x006EEA70, 80, 0x0F219AFA},
    {0x006BC748, 240, 0x1BA64BA3}, {0x006BC9EC, 336, 0x753C20F9},
    {0x00767FBC, 12, 0x3F9804BC}, {0x006D8374, 156, 0xCFD4990E}, {0x00616238, 88, 0xD6ECF85A},
    {0x00615500, 112, 0xAD860C39}, {0x00615C3C, 112, 0x54FB2486}, {0x00700504, 112, 0x34D65CAB},
    {0x007009B0, 260, 0x593D3E6A}, {0x0061545C, 148, 0x5496C25C},
    {vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD}, {Save_GetCurrentPlayer_addr, 16, 0x18D2DFA5},
    {0x002FAF48, 28, 0x569C7A45}, {Save_GetPlayerByOnlineSlot_addr, 32, 0x7DD472E6},
};
static_assert(FirstWord + WordCount <= 0xBA && BitOffset + WordCount * 4 <= sizeof(AcnlPlayerSave));
static_assert(SizeOffset + 72 * 2 == 0xA318 && SizeOffset + 144 * 2 == 0xA3A8);
static_assert(SizeOffset + sizeof(Sizes) <= sizeof(AcnlPlayerSave));
bool ready = false;
Sizes defaults{};

template<class T> bool Load(Address address, T &out) {
    if (!memory::Readable(address, sizeof(T))) return false;
    std::memcpy(&out, reinterpret_cast<const void *>(address), sizeof(T));
    return true;
}
bool Writable(Address address, std::size_t size) {
    MemInfo area; PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&area, &page, address)) && area.state != MEMSTATE_FREE &&
           (area.perm & MEMPERM_READ) && (area.perm & MEMPERM_WRITE) && address >= area.base_addr &&
           address - area.base_addr <= area.size && size <= area.size - (address - area.base_addr);
}
bool Context(Identity &out, save_unlock::Phase phase = save_unlock::Phase::Capture) {
    out = {};
    if (!ready) return false;
    const auto own = save_unlock::Current(phase);
    if (!own || !Writable(own.save + BitOffset, WordCount * sizeof(std::uint32_t)) ||
        !Writable(own.save + SizeOffset, sizeof(Sizes))) return false;
    out = {own.garden, own.save, own.scene, own.actor, own.net, own.playerId, own.townId, own.slot};
    return true;
}
bool ReadRecord(const Identity &owner, Record &record) {
    return Load(owner.save + BitOffset, record.bits) && Load(owner.save + SizeOffset, record.sizes);
}
void WriteDiff(const Identity &owner, const Record &old, const Record &next) {
    // 最大サイズを先に更新し、登録ビットは最後。対象外の欄は書き込みさえしない。
    auto *sizes = reinterpret_cast<std::uint16_t *>(owner.save + SizeOffset);
    auto *bits = reinterpret_cast<std::uint32_t *>(owner.save + BitOffset);
    for (unsigned i = 0; i < SizeCount; ++i)
        if (old.sizes[i] != next.sizes[i]) sizes[i] = next.sizes[i];
    for (unsigned i = 0; i < WordCount; ++i)
        if (old.bits[i] != next.bits[i]) bits[i] = next.bits[i];
    __dmb();
}
} // namespace

bool Wire() {
    ready = false;
    defaults = {};
    if (!save_unlock::VerifyOwner() || !VerifyNative(Checks)) return false;
    for (unsigned c = 0; c < std::size(Categories); ++c) {
        const auto range = Categories[c];
        for (unsigned i = 0; i < range.count; ++i) {
            auto &value = defaults[range.size_first + i];
            if (!Load(Baselines[c] + Strides[c] * i, value) || !value || value > MaxSize) return false;
        }
    }
    // 必要な174値だけを照合する。表の全行を1バイトずつ読む起動時の負担を避ける。
    return ready = core::Crc32({reinterpret_cast<const std::uint8_t *>(defaults.data()), sizeof(defaults)}) == 0xF126EBD3;
}
void Shutdown() { ready = false; defaults = {}; }
bool Capture(Identity &out) {
    out = {};
    if (!ready) return false;
    return Context(out);
}
Result Apply(const Identity &selected, Kind kind, bool fill) {
    if (!ready) return Result::Unsupported;
    Identity current;
    Record old, observed;
    if (!Context(current, save_unlock::Phase::Commit) || current != selected || !ReadRecord(current, old)) return Result::NotReady;
    auto next = old;
    const auto result = Change(selected, current, next, defaults, kind, fill);
    if (result != Result::Ok) return result;
    if (!Context(current, save_unlock::Phase::Commit) || current != selected || !ReadRecord(current, observed) || observed != old)
        return Result::NotReady;
    // ゲームのフレーム内で同期して更新する。Process::Pause はこのスレッド自身の
    // フレーム停止を待つためここから呼ばない。
    WriteDiff(current, old, next);
    if (!Context(current, save_unlock::Phase::Commit) || current != selected || !ReadRecord(current, observed)) return Result::Failed;
    if (observed == next) return Result::Ok;
    // 同じ本人と領域が有効な時だけ、書いた値のままである欄を元に戻す。
    // 他の変更が入った欄を上書きせず、純正セーブは呼ばない。
    const auto rollback = Rollback(old, next, observed);
    WriteDiff(current, observed, rollback);
    return Result::Failed;
}
} // namespace gohan::game::unlock_book
