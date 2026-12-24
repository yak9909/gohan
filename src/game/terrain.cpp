#include "game/terrain.hpp"
#ifdef GOHAN_DEV
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/romfs.hpp"
#include "game/town_buildings.hpp"
#include <cstring>

namespace gohan::game::terrain {
namespace {
using Address = std::uintptr_t;
constexpr Address TownBase = 0x002FAF48, FieldData = 0x002FE9D4, CellData = 0x00316ECC, CopyAttributes = 0x006F91B0, FindPassage = 0x006A64F8;
constexpr Address StampBuildings = 0x00242944, Occupancy = 0x0024220C, Reload = 0x005B4F98, ToHouse = 0x005B5034, RoomData = 0x00308110, SaveBusy = 0x006070CC;
constexpr Address NameTable = 0x009484D4, KindTable = 0x00948BE1, Facing = 0x0096FC06, SaveIds = 0x00AA7990;
constexpr unsigned SavedMap = 0x53404, TownField = 1, Identity = 21926 + 22; // Identity: 住人の記録の中の、村の番号と名前
constexpr CodeCheck Checks[] = {{TownBase, 12, 0x1BE8F97C}, {FieldData, 12, 0xB7D20544}, {CellData, 12, 0xD108F684}, {CopyAttributes, 12, 0x14606BA7},
                                {FindPassage, 12, 0x417D137A}, {StampBuildings, 12, 0xD77F5C12}, {Occupancy, 12, 0xE9DD538D}, {Reload, 12, 0x81AC2E94},
                                {ToHouse, 12, 0x0A77CA60}, {RoomData, 12, 0xFA413165}, {SaveBusy, 12, 0xB4F72E75}};
bool ready = false;

std::uint16_t *Saved() {
    const auto base = reinterpret_cast<Address (*)()>(TownBase)();
    return memory::Readable(base + SavedMap, sizeof(Map)) ? reinterpret_cast<std::uint16_t *>(base + SavedMap) : nullptr;
}
std::uint16_t *Live(unsigned x, unsigned y) {
    const auto field = reinterpret_cast<Address (*)(unsigned)>(FieldData)(TownField);
    if (!memory::Readable(field, 36)) return nullptr;
    const auto cell = reinterpret_cast<Address (*)(Address, unsigned, unsigned)>(CellData)(field, x, y);
    return memory::Readable(cell, 2) ? reinterpret_cast<std::uint16_t *>(cell) : nullptr;
}
struct Native {
    bool home = false; // 自分のいる区画が替わるので、自分の家の前へ出る
    static bool Read(switch_watch::Sample &out) { return switch_watch::Read(out); }
    bool Leave() const {
        auto *room = reinterpret_cast<void *(*)()>(RoomData)();
        if (home) return reinterpret_cast<int (*)(void *, unsigned, int, int, int, int)>(ToHouse)(room, *reinterpret_cast<const std::uint8_t *>(SaveIds), 1, 0, 1, 1) != 0;
        std::array<float, 3> at;
        if (!player::Position(at)) return false;
        return reinterpret_cast<int (*)(void *, int, const float *, const void *, int, int, int, int, int)>(Reload)(room, 0, at.data(), reinterpret_cast<const void *>(Facing), 6, 0, 0, 1, 1) != 0;
    }
    // ゲームがセーブを読み込んだ時と同じ順で作り直す。
    static bool Write(const Map &map) {
        auto *saved = Saved();
        std::array<std::uint16_t *, Cells> live;
        for (unsigned y = 0; y < Height; ++y) for (unsigned x = 0; x < Width; ++x)
            if (!(live[At(x, y)] = Live(x, y))) return false;
        if (!saved || reinterpret_cast<int (*)()>(SaveBusy)()) return false;
        for (unsigned i = 0; i < Cells; ++i) saved[i] = *live[i] = map[i];
        reinterpret_cast<void (*)(unsigned)>(CopyAttributes)(TownField);
        reinterpret_cast<void (*)()>(FindPassage)();
        reinterpret_cast<void (*)(int, int)>(StampBuildings)(0, 0);
        reinterpret_cast<void (*)()>(Occupancy)();
        return true;
    }
};
Swap<Native> swap;
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
bool Read(Map &out) {
    const auto *saved = ready ? Saved() : nullptr;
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
bool HasBuilding(unsigned cell) {
    town::Slot slots[town::Slots];
    if (!town::ReadSlots(slots)) return false;
    for (const auto &s : slots) if (s.id < town::EmptyId && s.x / TilesPerAcre < Width && s.y / TilesPerAcre < Height && At(s.x / TilesPerAcre, s.y / TilesPerAcre) == cell) return true;
    return false;
}
bool PlayerCell(unsigned &cell) {
    unsigned x = 0, y = 0;
    if (!town::PlayerTile(x, y) || x / TilesPerAcre >= Width || y / TilesPerAcre >= Height) return false;
    cell = At(x / TilesPerAcre, y / TilesPerAcre);
    return true;
}
bool Town(std::array<std::uint8_t, Backup::IdentityBytes> &out) {
    const auto save = reinterpret_cast<Address>(player::LocalSave());
    if (!save || !memory::Readable(save + Identity, out.size())) return false;
    std::memcpy(out.data(), reinterpret_cast<const void *>(save + Identity), out.size());
    return true;
}
std::string ModelPath(std::uint16_t number) { return std::string("Bg/Outdoor/Models/") + Name(number) + ".bcres"; }
std::uint32_t ModelBytes(const char *path) {
    static romfs::Session session;
    std::uint32_t bytes = 0;
    const auto status = session.Visit(path, [](const romfs::Reader &r, void *out) {
        *static_cast<std::uint32_t *>(out) = std::uint32_t(r.size);
        return romfs::Failure::None;
    }, &bytes);
    return status.ready ? bytes : 0;
}
Refusal Ready() {
    if (!ready) return Refusal::Unsupported;
    switch_watch::Sample s;
    if (swap.Busy() || !switch_watch::Read(s) || s[switch_watch::NextRoom] < 0xA5 || s[switch_watch::Requested] != 0xFFFF || !s[switch_watch::Actor]) return Refusal::Moving;
    if (s[switch_watch::Room] != 0 || !town::InVillage()) return Refusal::NotInTown;
    if (!clock::Offline()) return Refusal::Online;
    return reinterpret_cast<int (*)()>(SaveBusy)() ? Refusal::Saving : Refusal::None;
}
Refusal Apply(const Map &map) {
    if (const auto why = Ready(); why != Refusal::None) return why;
    Map now;
    unsigned here = 0;
    if (!Read(now)) return Refusal::Unsupported;
    for (const auto n : map) if (n >= Numbers || !ForTown(Name(n))) return Refusal::Unsupported;
    const bool home = !PlayerCell(here) || now[here] != map[here];
    swap = Swap<Native>{Native{home}};
    return swap.Start(map) ? Refusal::None : Refusal::Refused;
}
Event Step() { return swap.Step(); }
bool Busy() { return swap.Busy(); }
} // namespace gohan::game::terrain
#endif
