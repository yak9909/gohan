#include "game/terrain_town.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/town_buildings.hpp"
#include <cstring>

namespace gohan::game::terrain {
namespace {
using Address = std::uintptr_t;
constexpr Address TownBase = 0x002FAF48, NameTable = 0x009484D4, KindTable = 0x00948BE1;
// 地図の印に付く条件: 空き家などで出さない家、キャンプ場の印を出してよいか、工事中の公共事業（あるか・番号・マス）。
constexpr Address HideMark = 0x006CB3EC, CampOpen = 0x006CABDC, WorkActive = 0x003146D4, WorkId = 0x0030245C, WorkX = 0x00717620, WorkY = 0x00717644;
constexpr unsigned SavedMap = 0x53404;
constexpr CodeCheck Checks[] = {{TownBase, 12, 0x1BE8F97C}, {HideMark, 16, 0x90F8AEC0}, {CampOpen, 32, 0x13AF5C4C}, {WorkActive, 16, 0xC15DC6B9},
                                {WorkId, 8, 0x064F499D}, {WorkX, 8, 0x339A184A}, {WorkY, 8, 0xE49B9F4B}, {generated::vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD}};
bool ready = false;
} // namespace

bool WireTown() { return ready || (ready = VerifyNative(Checks)); }
std::uint16_t *SavedNumbers() {
    const auto base = reinterpret_cast<Address (*)()>(TownBase)();
    return memory::Readable(base + SavedMap, sizeof(Map)) ? reinterpret_cast<std::uint16_t *>(base + SavedMap) : nullptr;
}
bool Read(Map &out) {
    const auto *saved = ready ? SavedNumbers() : nullptr;
    if (!saved) return false;
    std::memcpy(out.data(), saved, sizeof(out));
    for (const auto n : out) if (n >= Numbers) return false;
    return true;
}
const char *Name(std::uint16_t number) {
    const auto *name = ready && number < Numbers ? reinterpret_cast<const char *const *>(NameTable)[number] : nullptr;
    return name ? name : "";
}
std::uint8_t Kind(std::uint16_t number) { return ready && number < Numbers ? reinterpret_cast<const std::uint8_t *>(KindTable)[number] : 0; }
unsigned Marks(std::span<Mark> out) {
    town::Slot slots[town::Slots];
    if (!ready || !town::ReadSlots(slots)) return 0;
    const auto ask = [](Address at) { return reinterpret_cast<int (*)()>(at)(); };
    constexpr unsigned Here = 4; // この本体のプレイヤー
    const unsigned own = reinterpret_cast<generated::vc_PLAYER_2_PPOFFSET_t>(generated::vc_PLAYER_2_PPOFFSET_addr)(Here);
    const bool working = ask(WorkActive) != 0;
    unsigned count = 0;
    for (const auto &slot : slots) {
        if (count == out.size()) break;
        if (slot.id >= town::EmptyId || slot.x < TilesPerAcre || reinterpret_cast<int (*)(int)>(HideMark)(slot.id)) continue;
        int kind = MarkOf(slot.id, own);
        if (working && ask(WorkId) == slot.id && ask(WorkX) == slot.x && ask(WorkY) == slot.y) kind = MarkWork;
        if (kind < 0 || (kind == MarkCamp && !ask(CampOpen))) continue;
        out[count++] = {slot.x, slot.y, std::uint8_t(kind)};
    }
    return count;
}
} // namespace gohan::game::terrain
