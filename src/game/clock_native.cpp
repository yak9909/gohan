#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"

namespace gohan::game::clock {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(sizeof(GohanNativeDate) == 12 && sizeof(Date) == 12);
// 特別な時計の部屋（部屋の旗）。
constexpr unsigned SpecialClockRooms = 0x180000;
constexpr int TimeMenuId = 0x2E; // 時刻の設定の窓
// 通信の管理の +78440 が自分の番号、+78444 の下位 4 ビットが参加している人。
constexpr unsigned NetOwnIndex = 78440, NetPeers = 78444;
bool ready = false;
} // namespace
bool Wire() {
    const CodeCheck checks[] = {
        {ChatDateRead_addr, 4, ChatDateRead_crc32}, {ChatDateWrite_addr, 4, ChatDateWrite_crc32},
        {ChatDateStore_addr, 4, ChatDateStore_crc32}, {ChatMenuOpen_addr, 4, ChatMenuOpen_crc32},
        {ChatMenuIdle_addr, 4, ChatMenuIdle_crc32}, {ChatNetFlag_addr, 4, ChatNetFlag_crc32},
        {ChatRoomFlags_addr, 4, ChatRoomFlags_crc32},
    };
    ready = VerifyNative(checks);
    return ready;
}
void Shutdown() { ready = false; }
bool Read(Date &out) {
    if (!ready) return false;
    const auto *date = CALL(Date_GetRaw)();
    if (!date) return false;
    out.year = date->year; out.month = date->month; out.day = date->day; out.weekday = date->weekday;
    out.hour = date->hour; out.minute = date->minute; out.second = date->second; out.millis = date->millis;
    return true;
}
bool Write(const Date &d) {
    if (!ready) return false;
    alignas(8) GohanNativeDate date{d.year, d.month, d.day, d.weekday, d.hour, d.minute, d.second, d.millis};
    CALL(Time_SetFromDate)(&date);
    reinterpret_cast<void (*)()>(Time_StoreToSave_addr)();
    return true;
}
std::uint32_t Room() { return static_cast<std::uint32_t>(CALL(Room_GetCurrentId)()); }
bool NormalClockRoom() { return ready && !CALL(Room_HasFlags)(SpecialClockRooms, static_cast<int>(Room())); }
bool Offline() {
    if (!ready || CALL(NetGame_GetFlag132AD)() != 0) return false;
    auto *net = static_cast<std::uint8_t *>(*reinterpret_cast<g_NetGameMgrPtr_t *>(g_NetGameMgrPtr_addr));
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(net))) return false;
    const unsigned own = net[NetOwnIndex], peers = net[NetPeers] & 0x0F;
    return peers == 0 || (own < 4 && (peers & ~(1u << own)) == 0);
}
bool RequestTimeMenu() { return ready && CALL(Menu_RequestOpen)(TimeMenuId, 0) != 0; }
bool MenuIdle() { return ready && CALL(Menu_IsIdleAndEmpty)(); }
#undef CALL
} // namespace gohan::game::clock
