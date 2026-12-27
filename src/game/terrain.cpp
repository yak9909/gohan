#include "game/terrain.hpp"
#ifdef GOHAN_DEV
#include "game/clock.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/romfs.hpp"
#include "game/town_buildings.hpp"
#include <algorithm>
#include <cstring>
#include <string_view>

namespace gohan::game::terrain {
namespace {
using Address = std::uintptr_t;
constexpr Address TownBase = 0x002FAF48, FieldData = 0x002FE9D4, CellData = 0x00316ECC, CopyAttributes = 0x006F91B0, FindPassage = 0x006A64F8;
constexpr Address StampBuildings = 0x00242944, Occupancy = 0x0024220C, Reload = 0x005B4F98, ToHouse = 0x005B5034, RoomData = 0x00308110, SaveBusy = 0x006070CC;
constexpr Address NameTable = 0x009484D4, KindTable = 0x00948BE1, Facing = 0x0096FC06, SaveIds = 0x00AA7990;
// 地図の印に付く条件: 空き家などで出さない家、キャンプ場の印を出してよいか、工事中の公共事業（あるか・番号・マス）。
constexpr Address HideMark = 0x006CB3EC, CampOpen = 0x006CABDC, WorkActive = 0x003146D4, WorkId = 0x0030245C, WorkX = 0x00717620, WorkY = 0x00717644;
constexpr Address CanStand = 0x0051BA60; // (x, y) 物・建物・水・崖が無く、人が立てるマスか
constexpr unsigned SavedMap = 0x53404, TownField = 1, Identity = 21926 + 22; // Identity: 住人の記録の中の、村の番号と名前
constexpr CodeCheck Checks[] = {{TownBase, 12, 0x1BE8F97C}, {FieldData, 12, 0xB7D20544}, {CellData, 12, 0xD108F684}, {CopyAttributes, 12, 0x14606BA7},
                                {FindPassage, 12, 0x417D137A}, {StampBuildings, 12, 0xD77F5C12}, {Occupancy, 12, 0xE9DD538D}, {Reload, 12, 0x81AC2E94},
                                {ToHouse, 12, 0x0A77CA60}, {RoomData, 12, 0xFA413165}, {SaveBusy, 12, 0xB4F72E75}, {CanStand, 32, 0xCD4860E9},
                                {HideMark, 16, 0x90F8AEC0}, {CampOpen, 32, 0x13AF5C4C}, {WorkActive, 16, 0xC15DC6B9}, {WorkId, 8, 0x064F499D},
                                {WorkX, 8, 0x339A184A}, {WorkY, 8, 0xE49B9F4B}, {generated::vc_PLAYER_2_PPOFFSET_addr, 16, 0x58DEC2FD}};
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
bool Leaving() {
    switch_watch::Sample s;
    return !switch_watch::Read(s) || s[switch_watch::Requested] != 0xFFFF;
}
bool stranded = false; // 替えた後の村に、立てるマスが見つからなかった
// 足元の地形が替わった後、崖や水の中に残らないようにする。立てるマスにいれば、高さだけを合わせる。
bool Settle() {
    auto *actor = player::LocalActor();
    unsigned x = 0, y = 0;
    if (!actor || !player::WorldGrid(x, y)) return false;
    const Tile here{int(x), int(y)};
    Tile to = here;
    if (!NearestTile(here, [](Tile t) { return reinterpret_cast<int (*)(int, int)>(CanStand)(t.x, t.y) != 0; }, to)) return false;
    constexpr float Size = 32;
    if (to.x != here.x || to.y != here.y) player::SetXZ(actor, (float(to.x) + .5f) * Size, (float(to.y) + .5f) * Size);
    std::array<float, 3> at;
    if (!player::Position(at)) return false;
    player::SetHeight(actor, reinterpret_cast<float (*)(const float *, unsigned)>(generated::Field_GetGroundHeightAtWorld_addr)(at.data(), 0));
    return true;
}
bool WriteLive(const Map &map) {
    unsigned cell = 0;
    const auto *saved = Saved();
    const bool under = saved && PlayerCell(cell) && saved[cell] != map[cell];
    if (!Native::Write(map)) return false;
    stranded = under && !Settle();
    return true;
}
LiveSwap<LiveNative> live{LiveNative{WriteLive, Leaving}};
ReloadWhy why_reload = ReloadWhy::None;
Map wanted{};              // その場で替えている途中の地形
unsigned retry = 0;        // その場で続けられず、部屋の読み直しを頼むまでの残りフレーム
bool written = false;      // 番号を書いた後の、部屋の読み直し
constexpr unsigned RetryLimit = 600;
} // namespace

bool Wire() {
    WireLive(); // 使えない版では、いつも部屋を読み直す
    return ready = VerifyNative(Checks);
}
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
bool PlayerCell(unsigned &cell) {
    unsigned x = 0, y = 0;
    if (!town::PlayerTile(x, y) || x / TilesPerAcre >= Width || y / TilesPerAcre >= Height) return false;
    cell = At(x / TilesPerAcre, y / TilesPerAcre);
    return true;
}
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
bool ApplyLive(const Map &map, std::span<const std::uint32_t, Cells> sizes) {
    Map now;
    if (Ready() != Refusal::None || !Read(now)) return false;
    for (const auto n : map) if (n >= Numbers || !ForTown(Name(n))) return false;
    why_reload = CanLive(now, map);
    if (why_reload != ReloadWhy::None || !live.Start(now, map, sizes)) return false;
    wanted = map;
    stranded = false;
    return true;
}
Refusal Apply(const Map &map, std::span<const std::uint32_t, Cells> sizes) {
    if (const auto why = Ready(); why != Refusal::None) return why;
    Map now;
    unsigned here = 0;
    if (!Read(now)) return Refusal::Unsupported;
    for (const auto n : map) if (n >= Numbers || !ForTown(Name(n))) return Refusal::Unsupported;
    if (ApplyLive(map, sizes)) return Refusal::None;
    const bool home = !PlayerCell(here) || now[here] != map[here];
    written = false;
    swap = Swap<Native>{Native{home}};
    return swap.Start(map) ? Refusal::None : Refusal::Refused;
}
Event Step() {
    StepLive();
    switch (live.Step()) {
    case LiveEvent::None: break;
    case LiveEvent::Done:
        if (!stranded) return Event::Done;
        why_reload = ReloadWhy::Player; // 立つ所が無いので、家の前へ出る
        retry = RetryLimit;
        break;
    case LiveEvent::Cancelled: return Event::Cancelled;
    case LiveEvent::NeedsReload:
        why_reload = ReloadWhy::Memory;
        retry = RetryLimit;
        break;
    }
    if (retry) { // 番号はもう書いてある。消えた区画は、部屋を作り直して出す
        swap = Swap<Native>{Native{stranded}};
        written = true;
        if (swap.Start(wanted)) retry = 0;
        else if (!--retry) return Event::Broken;
        return Event::None;
    }
    const auto event = swap.Step();
    // 書いた後なら、書き直す時機を逃しても、次の部屋は新しい番号で作られる。
    return event == Event::Cancelled && written ? Event::Done : event;
}
bool Busy() { return live.Busy() || retry || swap.Busy(); }
bool Changing() { return live.Busy(); }
ReloadWhy LastReload() { return why_reload; }
void Shutdown() { ShutdownLive(); }
} // namespace gohan::game::terrain
#endif
