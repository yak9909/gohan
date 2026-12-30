#include "game/terrain.hpp"
#ifdef GOHAN_DEV
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/romfs.hpp"
#include "game/switch_watch.hpp"
#include "game/terrain_actors.hpp"
#include "game/town_buildings.hpp"
#include <algorithm>
#include <cstring>
#include <string_view>

namespace gohan::game::terrain {
namespace {
using Address = std::uintptr_t;
constexpr Address FieldData = 0x002FE9D4, CellData = 0x00316ECC, CopyAttributes = 0x006F91B0, FindPassage = 0x006A64F8;
constexpr Address StampBuildings = 0x00242944, Occupancy = 0x0024220C, SaveBusy = 0x006070CC;
constexpr Address CanStand = 0x0051BA60; // (x, y) 物・建物・水・崖が無く、人が立てるマスか
constexpr unsigned TownField = 1, Identity = 21926 + 22; // Identity: 住人の記録の中の、村の番号と名前
constexpr CodeCheck Checks[] = {{FieldData, 12, 0xB7D20544}, {CellData, 12, 0xD108F684}, {CopyAttributes, 12, 0x14606BA7},
                                {FindPassage, 12, 0x417D137A}, {StampBuildings, 12, 0xD77F5C12}, {Occupancy, 12, 0xE9DD538D},
                                {SaveBusy, 12, 0xB4F72E75}, {CanStand, 32, 0xCD4860E9}};
bool ready = false;

std::uint16_t *Live(unsigned x, unsigned y) {
    const auto field = reinterpret_cast<Address (*)(unsigned)>(FieldData)(TownField);
    if (!memory::Readable(field, 36)) return nullptr;
    const auto cell = reinterpret_cast<Address (*)(Address, unsigned, unsigned)>(CellData)(field, x, y);
    return memory::Readable(cell, 2) ? reinterpret_cast<std::uint16_t *>(cell) : nullptr;
}
// ゲームがセーブを読み込んだ時と同じ順で作り直す。
bool Write(const Map &map) {
    auto *saved = SavedNumbers();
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
bool Leaving() {
    switch_watch::Sample s;
    return !switch_watch::Read(s) || s[switch_watch::Requested] != 0xFFFF;
}
// 足元の地形が替わった後、崖や水の中に残らないようにする。立てるマスにいれば、高さだけを合わせる。
void Settle() {
    auto *actor = player::LocalActor();
    unsigned x = 0, y = 0;
    if (!actor || !player::WorldGrid(x, y)) return;
    const Tile here{int(x), int(y)};
    Tile to = here;
    if (!NearestTile(here, [](Tile t) { return reinterpret_cast<int (*)(int, int)>(CanStand)(t.x, t.y) != 0; }, to)) to = here; // どこにも立てなければ、今の所で高さだけを合わせる
    constexpr float Size = 32;
    if (to.x != here.x || to.y != here.y) player::SetXZ(actor, (float(to.x) + .5f) * Size, (float(to.y) + .5f) * Size);
    std::array<float, 3> at;
    if (!player::Position(at)) return;
    player::SetHeight(actor, reinterpret_cast<float (*)(const float *, unsigned)>(generated::Field_GetGroundHeightAtWorld_addr)(at.data(), 0));
}
bool WriteLive(const Map &map) {
    unsigned cell = 0;
    Map now;
    if (!Read(now)) return false;
    const bool under = PlayerCell(cell) && now[cell] != map[cell];
    actors::Before(now, map);
    if (!Write(map)) return false;
    actors::After();
    if (under) Settle();
    return true;
}
LiveSwap<LiveNative> live{LiveNative{WriteLive, Leaving}};
} // namespace

bool Wire() {
    WireLive(); // 使えない版では、替えられない
    actors::Wire();
    return ready = WireTown() && VerifyNative(Checks);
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
bool ModelBytes(std::span<const std::string> names, std::span<std::uint32_t> out) {
    struct Wanted { std::span<const std::string> names; std::span<std::uint32_t> out; } wanted{names, out};
    const auto visit = [](void *context, const char *path, std::uint64_t bytes) {
        constexpr std::string_view Folder = "Bg/Outdoor/Models/", Suffix = ".bcres";
        std::string_view name(path);
        if (!name.starts_with(Folder)) return;
        name.remove_prefix(Folder.size());
        name.remove_suffix(Suffix.size());
        const auto &w = *static_cast<Wanted *>(context);
        for (std::size_t i = 0; i < w.names.size(); ++i) if (w.names[i] == name) w.out[i] = std::uint32_t(bytes);
    };
    std::fill(out.begin(), out.end(), 0u);
    romfs::Session session;
    if (names.size() != out.size() || session.List(false, ".bcres", visit, &wanted) != romfs::Failure::None) return false;
    // 更新にある物は、そちらの大きさ。更新が無いのはよいが、途中で読めなくなったら信じない。
    const auto update = session.List(true, ".bcres", visit, &wanted);
    return update == romfs::Failure::None || update == romfs::Failure::Open;
}
Refusal Ready() {
    if (!ready) return Refusal::Unsupported;
    switch_watch::Sample s;
    if (Busy() || !switch_watch::Read(s) || s[switch_watch::NextRoom] < 0xA5 || s[switch_watch::Requested] != 0xFFFF || !s[switch_watch::Actor]) return Refusal::Moving;
    if (s[switch_watch::Room] != 0 || !town::InVillage()) return Refusal::NotInTown;
    if (!clock::Offline()) return Refusal::Online;
    return reinterpret_cast<int (*)()>(SaveBusy)() ? Refusal::Saving : Refusal::None;
}
Refusal Apply(const Map &map, std::span<const std::uint32_t, Cells> sizes) {
    if (const auto why = Ready(); why != Refusal::None) return why;
    Map now;
    if (!Read(now)) return Refusal::Unsupported;
    for (const auto n : map) if (n >= Numbers || !ForTown(Name(n))) return Refusal::Unsupported;
    if (const auto why = CanLive(); why != Blocked::None) return why == Blocked::Cells || why == Blocked::Shadows ? Refusal::Preparing : Refusal::Refused;
    return live.Start(now, map, sizes) ? Refusal::None : Refusal::Refused;
}
Event Step() {
    StepLive();
    return live.Step();
}
bool Busy() { return live.Busy(); }
void Shutdown() { ShutdownLive(); }
} // namespace gohan::game::terrain
#endif
