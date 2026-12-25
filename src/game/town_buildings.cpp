#include "game/town_buildings.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include <cstring>

namespace gohan::game::town {
namespace {
using namespace generated;
template <class F> F Fn(std::uintptr_t address) { return reinterpret_cast<F>(address); }
template <class T> T &At(std::uintptr_t base, std::uint32_t offset) { return *reinterpret_cast<T *>(base + offset); }
template <class T> T &Global(std::uintptr_t address) { return *reinterpret_cast<T *>(address); }

// セーブの建物表（村のセーブの先頭 + 0x4BE80）: +4 が使用数（u8）、+8 から 4 B × 56。
constexpr std::uint32_t BuildingData = 0x4BE80, CountOffset = 4, SlotsOffset = 8;
// マイデザインの看板・顔出し看板の表（村のセーブの先頭 + 0x4BF70 から 8 枚、1 枚 0x878 B。空きは x = y = ~0）。
constexpr std::uint32_t StandsOffset = 0x4BF70 - BuildingData, StandBytes = 0x878, StandPattern = 0x870;
constexpr std::uint32_t StandEmpty = 0xFFFFFFFFu;

// 建物の管理役（BsStrcMgr）の一覧（{数, 容量, 配列}）。
constexpr std::uint32_t ListPlayerHouse = 0x6758, ListNpcHouse = 0x6774, ListBridge = 0x67CC, ListOther = 0x68C0;
constexpr std::uint32_t AllLists[] = {0x6758, 0x6774, 0x67A8, 0x67CC, 0x68A0, 0x68B0, 0x68C0, 0x6A5C};
constexpr std::uint32_t ResourceMgr = 0xF24, ResourceFreeHead = 0x563C, ResourceNodeNext = 8;
constexpr unsigned SpawnFreeEntries = 3;       // 公共事業 1 種類のファイル数の最大
constexpr std::uint32_t SpawnFreeHeap = 0x30000; // 公共事業 1 種類の資源の最大の 2 倍を切り上げ
// 建物の実体（アクター）の欄。
constexpr std::uint32_t ActorPosition = 0x14, ActorDestroying = 0x0F, ActorBuildingId = 0x66, ActorHouseFlag = 0x5C0;
// 影の管理（BsShadowMapMgr）: +100 が影のコマンドの件数。表は 1 件 {番地, 語数}、並びは橋などの一覧と同じ。
constexpr std::uint32_t ShadowCount = 100;
// 足元 16 × 16 の (7, 7) が建物の (x, y)。アイテムを作り直させる範囲。
constexpr int FootprintBefore = 7, FootprintAfter = 8;
constexpr int FieldTilesX = 0x70, FieldTilesY = 0x60; // fgobj の区画（112 × 96 マス）
constexpr unsigned OccupancyWidth = 112, OccupancyHeight = 96;
// 下画面の村の地図。基本の管理役のプロセスの欄（20 B 間隔、0x400 個）から村の地図を探す。
constexpr unsigned BaseSlots = 0x400, BaseSlotStride = 20;
constexpr std::uint32_t MapInProcess = 0xA7C, MapCreateStep = 0x578, MapIconStride = 0x314;
constexpr std::uint32_t MapCountB = 0xB3AC, MapCountA = 0xB3B0;
struct IconPool { std::uint32_t offset; unsigned count; };
constexpr IconPool MapBuildingPools[] = {{0x0004, 14}, {0x2B1C, 10}, {0x49E4, 8}};
constexpr unsigned HeightSlots = 32; // 地面の高さは 5 ビットの段 × 8
constexpr std::uint32_t WaterRiver = 1;
constexpr unsigned MoveWaitFrames = 20; // 古い実体のメモリが返るのを待つ上限（30 fps で約 0.67 秒）

using PlaceFn = void (*)(unsigned x, unsigned y, unsigned id);
using VoidFn = void (*)();
using NameFn = const char *(*)(unsigned id);
using ProfileFn = std::uint32_t (*)(unsigned id);
using IsFn = bool (*)(unsigned id);
using HeightFn = float (*)(const float *pos, unsigned zero);
using SpawnFn = std::uintptr_t (*)(std::uint32_t profile, std::uintptr_t parent, std::uint32_t param, const float *pos,
                                   const std::uint16_t *rotation);
using DestroyFn = void (*)(std::uintptr_t actor);
using FreeSizeFn = std::uint32_t (*)(void *heap);
using MarkDirtyFn = void (*)(unsigned x, unsigned y, unsigned destroy);
using MapPlaceFn = void (*)(std::uintptr_t map, unsigned book, unsigned keep);
using IconVisibleFn = void (*)(std::uintptr_t icon, unsigned visible);
using IconUpdateFn = void (*)(std::uintptr_t icon);
using AttrAtFn = std::uint32_t (*)(const float *pos, unsigned room);
using WaterKindFn = std::uint32_t (*)(std::uint32_t code);
using RoomDataFn = std::uint32_t (*)();
using RoomIdFn = std::uint8_t (*)();
// 部屋の読み直しは実績のある渡し方（全部整数の語）をそのまま使う。
using ReloadFn = std::uint32_t (*)(std::uint32_t room_data, std::uint32_t room, const float *coords, const void *u0,
                                   std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t);

float spawn_position[3]; // 生成関数は位置の指す先を大域に残したまま返るので、静的な領域を渡す
void (*before_visual_change)() = nullptr;

struct MoveWait {
    bool active = false;
    std::uint16_t id = 0;
    std::uint8_t old_x = 0, old_y = 0, x = 0, y = 0;
    unsigned frames = 0;
    float stay[3]{};
} move_wait;

bool IsHeap(std::uintptr_t p) { return memory::IsHeapPointer(p) && (p & 3u) == 0; }

std::uintptr_t Data() {
    const auto garden = reinterpret_cast<std::uintptr_t>(Global<g_GardenSaveBasePtr_t>(g_GardenSaveBasePtr_addr));
    return garden < 0x08000000u ? 0 : garden + BuildingData;
}
Slot *SlotAt(std::uintptr_t data, unsigned i) {
    return data && i < Slots ? reinterpret_cast<Slot *>(data + SlotsOffset + 4 * i) : nullptr;
}
std::span<const Slot> SlotsOf(std::uintptr_t data) {
    return {reinterpret_cast<const Slot *>(data + SlotsOffset), Slots};
}
std::uint32_t ProfileOf(std::uint16_t id) { return Fn<ProfileFn>(Building_GetProfile_addr)(id); }

// ---- 看板（顔出し看板・マイデザインの看板）----
std::uintptr_t StandAt(std::uintptr_t data, unsigned i) { return data + StandsOffset + StandBytes * i; }
std::uint32_t &StandX(std::uintptr_t s) { return At<std::uint32_t>(s, StandPattern); }
std::uint32_t &StandY(std::uintptr_t s) { return At<std::uint32_t>(s, StandPattern + 4); }
int FreeStand(std::uintptr_t data) {
    for (unsigned i = 0; i < Stands; ++i)
        if (StandX(StandAt(data, i)) == StandEmpty && StandY(StandAt(data, i)) == StandEmpty) return int(i);
    return -1;
}
void StandPlace(std::uintptr_t data, unsigned x, unsigned y) {
    const int free = FreeStand(data);
    if (free < 0) return;
    const auto stand = StandAt(data, unsigned(free));
    StandX(stand) = x & 0xFF;
    StandY(stand) = y & 0xFF;
    // 残りの空きにも同じ模様を写す（ゲームの看板の置き方と同じ）。
    for (unsigned j = 0; j < Stands; ++j) {
        const auto other = StandAt(data, j);
        if (StandX(other) == StandEmpty && StandY(other) == StandEmpty)
            std::memcpy(reinterpret_cast<void *>(other), reinterpret_cast<const void *>(stand), StandPattern);
    }
}
void StandMove(std::uintptr_t data, unsigned ox, unsigned oy, unsigned nx, unsigned ny) {
    for (unsigned i = 0; i < Stands; ++i) {
        const auto s = StandAt(data, i);
        if (StandX(s) == ox && StandY(s) == oy) { StandX(s) = nx & 0xFF; StandY(s) = ny & 0xFF; return; }
    }
}
void StandRemove(std::uintptr_t data, unsigned x, unsigned y) {
    for (unsigned i = 0; i < Stands; ++i) {
        const auto s = StandAt(data, i);
        if (StandX(s) == x && StandY(s) == y) StandX(s) = StandY(s) = StandEmpty;
    }
}

// ---- 実体 ----
std::uintptr_t StrcMgr() { return reinterpret_cast<std::uintptr_t>(Global<g_BsStrcMgr_t>(g_BsStrcMgr_addr)); }
std::uint32_t &ListCount(std::uintptr_t mgr, std::uint32_t list) { return At<std::uint32_t>(mgr, list); }
std::uint32_t ListCapacity(std::uintptr_t mgr, std::uint32_t list) { return At<std::uint32_t>(mgr, list + 4); }
std::uintptr_t *ListArray(std::uintptr_t mgr, std::uint32_t list) { return At<std::uintptr_t *>(mgr, list + 8); }

bool IsNpcHouse(std::uint16_t id) {
    const auto *table = reinterpret_cast<const std::uint8_t *>(kNpcHouseBuildingIdTable_addr);
    for (unsigned i = 0; i < sizeof(kNpcHouseBuildingIdTable_t); ++i)
        if (table[i] == id) return true;
    return false;
}
bool CanSpawnInPlace(std::uint16_t id) {
    if (!rules::IsBuilding(id) || rules::IsSpecial(id)) return false;
    // 村の読み込みはこれが 0 か 165 の物だけを作る（商店街の物は 1 で外れる）。
    const auto filter = Fn<ProfileFn>(Building_GetVillageFilter_addr)(id);
    return filter == 0 || filter == 165;
}
std::uint32_t FreeSize(std::uintptr_t heap) { return Fn<FreeSizeFn>(sead_ExpHeap_getFreeSize_addr)(reinterpret_cast<void *>(heap)); }
// 共有の資源の枠に 1 種類分（最大 3 ファイル）を読む余裕があるか。尽きるとゲームの読み込みが落ちる。
bool ResourceRoom(std::uintptr_t mgr) {
    unsigned free = 0;
    for (auto node = At<std::uintptr_t>(mgr, ResourceFreeHead); node && free < SpawnFreeEntries;
         node = At<std::uintptr_t>(node, ResourceNodeNext)) {
        if (node < 0x08000000u) return false; // 一覧が壊れている疑い
        ++free;
    }
    if (free < SpawnFreeEntries) return false;
    const auto heap = At<std::uintptr_t>(mgr, ResourceMgr + 4);
    return IsHeap(heap) && FreeSize(heap) >= SpawnFreeHeap;
}
std::uintptr_t ParentHeap() { return reinterpret_cast<std::uintptr_t>(Global<g_BsStrcMgrParentHeap_t>(g_BsStrcMgrParentHeap_addr)); }
bool ParentRoom() {
    const auto heap = ParentHeap();
    return IsHeap(heap) && FreeSize(heap) >= rules::ParentReserve;
}

bool SpawnVisual(std::uint16_t id, unsigned x, unsigned y, ReloadWhy &why) {
    const auto mgr = StrcMgr();
    if (!mgr) { why = ReloadWhy::NoManager; return false; }
    if (!CanSpawnInPlace(id)) { why = ReloadWhy::Special; return false; }
    const auto profile = ProfileOf(id);
    const bool shared = rules::UsesSharedPool(profile);
    if (shared ? !ResourceRoom(mgr) : !ParentRoom()) {
        why = shared ? ReloadWhy::SharedPoolFull : ReloadWhy::ParentHeapLow;
        return false;
    }
    spawn_position[0] = float(32 * x + 16);
    spawn_position[1] = SpawnHeight(id, x, y);
    spawn_position[2] = float(32 * y + 16);
    const auto actor = Fn<SpawnFn>(Actor_SpawnByProfile_addr)(profile, mgr, id, spawn_position, nullptr);
    if (!actor) { why = ReloadWhy::SpawnFailed; return false; }
    // 読み込みの段と同じ一覧へ（管理役が毎フレーム読む）。
    std::uint32_t list = ListOther;
    if (id <= 3) list = At<std::uint8_t>(actor, ActorHouseFlag) == 0 ? ListPlayerHouse : ListBridge;
    else if (IsNpcHouse(id)) list = ListNpcHouse;
    else if (id == 92 || id == 104 || id == 199 || IsBridge(id)) list = ListBridge;
    auto &count = ListCount(mgr, list);
    if (count < ListCapacity(mgr, list)) ListArray(mgr, list)[count++] = actor;
    return true;
}

bool IsActorOf(std::uintptr_t actor, std::uint16_t id, unsigned x, unsigned y) {
    if (!actor || At<std::uint8_t>(actor, ActorDestroying) || At<std::uint8_t>(actor, ActorBuildingId) != id) return false;
    const auto *p = reinterpret_cast<const float *>(actor + ActorPosition);
    return int(p[0]) == int(32 * x + 16) && int(p[2]) == int(32 * y + 16);
}

// 影の表を一覧と同じ並びに保つ。一覧から抜いて表をそのままにすると、影の描画が一覧の数を越えて読み落ちる。
void DropShadowEntry(unsigned index) {
    const auto shadow = reinterpret_cast<std::uintptr_t>(Global<g_BsShadowMapMgr_t>(g_BsShadowMapMgr_addr));
    auto *table = reinterpret_cast<std::uint32_t *>(Global<g_BsShadowMapCommands_t>(g_BsShadowMapCommands_addr));
    if (!shadow || !table) return;
    auto &count = At<std::int32_t>(shadow, ShadowCount);
    const int n = count;
    if (int(index) >= n) return;
    for (int j = int(index) + 1; j < n; ++j) { table[2 * (j - 1)] = table[2 * j]; table[2 * (j - 1) + 1] = table[2 * j + 1]; }
    table[2 * (n - 1)] = table[2 * (n - 1) + 1] = 0;
    count = n - 1;
}

// 一覧から抜いてから削除を要求する。管理役は毎フレーム一覧を読み、実体の破棄は自分を一覧から外さない。
bool KillVisual(std::uint16_t id, unsigned x, unsigned y, ReloadWhy &why) {
    const auto mgr = StrcMgr();
    if (!mgr || rules::IsSpecial(id)) { why = mgr ? ReloadWhy::Special : ReloadWhy::NoManager; return false; }
    for (auto list : AllLists) {
        auto &count = ListCount(mgr, list);
        auto *array = ListArray(mgr, list);
        if (!array || count > ListCapacity(mgr, list)) continue;
        for (unsigned i = 0; i < count; ++i) {
            const auto actor = array[i];
            if (!IsActorOf(actor, id, x, y)) continue;
            if (list == ListBridge) DropShadowEntry(i);
            for (unsigned j = i + 1; j < count; ++j) array[j - 1] = array[j];
            array[--count] = 0;
            Fn<DestroyFn>(Actor_RequestDestroy_addr)(actor);
            return true;
        }
    }
    why = ReloadWhy::ActorNotFound;
    return false;
}

// 足元 16 × 16 のマスのアイテムを、今の地面で作り直させる。
void RefreshItems(unsigned x, unsigned y) {
    for (int dy = -FootprintBefore; dy <= FootprintAfter; ++dy)
        for (int dx = -FootprintBefore; dx <= FootprintAfter; ++dx) {
            const int tx = int(x) + dx, ty = int(y) + dy;
            if (tx < 0 || ty < 0 || tx >= FieldTilesX || ty >= FieldTilesY) continue; // ゲームの関数は境界を見ない
            Fn<MarkDirtyFn>(Field_MarkDirty_addr)(unsigned(tx), unsigned(ty), 1);
        }
}

std::uintptr_t FindMapVillage() {
    const auto mgr = reinterpret_cast<std::uintptr_t>(Global<g_BaseMgr_t>(g_BaseMgr_addr));
    if (!mgr) return 0;
    for (unsigned slot = 0; slot < BaseSlots; ++slot) {
        const auto proc = At<std::uintptr_t>(mgr, BaseSlotStride * slot);
        if (proc < 0x08000000u || At<std::uintptr_t>(proc, 0) != BsMenuMapVillage_vtable) continue;
        if (At<std::uint8_t>(proc, ActorDestroying) || At<std::uint32_t>(proc, MapCreateStep)) continue;
        return proc + MapInProcess;
    }
    return 0;
}

// 地図の建物アイコンを、画面が切り替わった時と同じ関数で置き直す（作りたての状態にしてから呼ぶ）。
MapState RefreshMap(std::uintptr_t data) {
    unsigned a = 0, b = 0;
    rules::CountMapPools(SlotsOf(data), a, b);
    if (rules::MapWouldCrash(a, b)) return MapState::Full;
    const auto map = FindMapVillage();
    if (!map) return MapState::NotFound;
    if (At<std::uint32_t>(map, MapCountB) > rules::MapPoolB || At<std::uint32_t>(map, MapCountA) > rules::MapCrashA)
        return MapState::NotFound; // 地図でない物を掴んだ疑い
    for (const auto &pool : MapBuildingPools)
        for (unsigned i = 0; i < pool.count; ++i) {
            const auto icon = map + pool.offset + MapIconStride * i;
            Fn<IconVisibleFn>(LytPaneHolder_SetVisible_addr)(icon, 0);
            Fn<IconUpdateFn>(MapIcon_Update_addr)(icon);
        }
    At<std::uint32_t>(map, MapCountB) = 0;
    At<std::uint32_t>(map, MapCountA) = 0;
    Fn<MapPlaceFn>(MapBase_PlaceBuildingIcons_addr)(map, 0, 1);
    return MapState::Refreshed;
}

void Reload(const float *coords) {
    const auto room_data = Fn<RoomDataFn>(vc_ROOMDAT_addr)();
    const auto room = Fn<RoomIdFn>(Room_GetCurrentId_addr)();
    Fn<ReloadFn>(vc_RELOADFUNC_addr)(room_data, room, coords, reinterpret_cast<const void *>(vc_U0DATA_addr), 6, 0, 0, 1, 1);
}

bool PlayerPosition(float (&out)[3]) {
    const auto actor = reinterpret_cast<std::uintptr_t>(player::LocalActor());
    if (!actor) return false;
    const auto *p = reinterpret_cast<const float *>(actor + ActorPosition);
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
    return true;
}

void RebuildCollision() {
    Fn<VoidFn>(Field_RebuildAttributes_addr)();
    Fn<VoidFn>(Building_RebuildOccupancy_addr)();
}

void ClearHighlight() { if (before_visual_change) before_visual_change(); }

Outcome FinishMove(std::uintptr_t data, unsigned ox, unsigned oy, unsigned nx, unsigned ny) {
    RefreshItems(ox, oy);
    RefreshItems(nx, ny);
    Outcome o;
    o.map = RefreshMap(data);
    return o;
}

// 共通の前提: 村の屋外・建物表・プレイヤー。
Result Ready(std::uintptr_t &data, float (&stay)[3]) {
    if (!InVillage()) return Result::NotInVillage;
    data = Data();
    if (!data) return Result::NoSaveData;
    if (!PlayerPosition(stay)) return Result::NoPlayer;
    return Result::Ok;
}
Outcome Fail(Result r) { Outcome o; o.result = r; return o; }
Outcome Reloaded(const float *stay, ReloadWhy why) {
    Reload(stay); // プレイヤーの位置は変えない（読み直す時も今の位置のまま）
    Outcome o;
    o.reloaded = true;
    o.why = why;
    return o;
}
} // namespace

bool InVillage() { return Global<g_CurrentRoomId_t>(g_CurrentRoomId_addr) == 0; }

bool ReadSlots(Slot (&out)[Slots]) {
    const auto data = Data();
    if (!data) return false;
    std::memcpy(out, reinterpret_cast<const void *>(data + SlotsOffset), sizeof(out));
    return true;
}

const char *NameOf(std::uint16_t id) {
    if (!rules::IsBuilding(id)) return "";
    const char *name = Fn<NameFn>(Building_GetName_addr)(id);
    return name ? name : "";
}
int NameMessage(std::uint16_t id) {
    // 252 種類分の符号付きの表。負は名前なし（番号 0 は本物の 1 件目）。
    if (id >= sizeof(kBuildingNameMessageIndexTable_t) / sizeof(std::int8_t)) return -1;
    const auto v = reinterpret_cast<const std::int8_t *>(kBuildingNameMessageIndexTable_addr)[id];
    return v < 0 ? -1 : int(v);
}

bool PlayerTile(unsigned &x, unsigned &y) { return player::WorldGrid(x, y); }

int SlotAtTile(unsigned x, unsigned y) {
    // 占有マップの 1 層目（村の建物）。112 × 96 バイト、値は建物表のスロット番号、空きは 0xFF。
    if (x >= OccupancyWidth || y >= OccupancyHeight) return -1;
    const auto *layer = reinterpret_cast<const std::uint8_t *const *>(g_FieldOccupancyLayers_addr)[1];
    if (!layer) return -1;
    const auto v = layer[OccupancyWidth * y + x];
    if (v == 0xFF || v >= Slots) return -1;
    const auto *slot = SlotAt(Data(), v);
    return slot && rules::IsBuilding(slot->id) ? int(v) : -1;
}

Capacity ReadCapacity() {
    Capacity c;
    const auto data = Data();
    if (!InVillage() || !data) return c;
    const auto slots = SlotsOf(data);
    for (const auto &s : slots) c.used += rules::IsBuilding(s.id);
    const auto kinds = rules::SharedKinds(slots, EmptyId, ProfileOf);
    c.kinds_left = kinds < rules::MaxSharedKinds ? rules::MaxSharedKinds - kinds : 0;
    const auto heap = ParentHeap();
    if (IsHeap(heap)) {
        c.parent_free = FreeSize(heap);
        c.parent_total = At<std::uint32_t>(heap, 0x20); // sead::ExpHeap の大きさ
    }
    c.valid = true;
    return c;
}

bool IsBridge(std::uint16_t id) { return rules::IsBuilding(id) && Fn<IsFn>(Building_IsBridge_addr)(id); }

float SpawnHeight(std::uint16_t id, unsigned x, unsigned y) {
    const float pos[3] = {float(32 * x + 16), 0.0f, float(32 * y + 16)};
    float h = Fn<HeightFn>(Field_GetGroundHeightAtWorld_addr)(pos, 0);
    if (IsBridge(id)) h += Global<g_BsStrcBridgeSpawnLift_t>(g_BsStrcBridgeSpawnLift_addr);
    return h;
}

namespace { std::uint32_t counted_room = 0; } // 橋の高さを数えた部屋
void ForgetHeights() { counted_room = 0; }
float CursorHeight(std::uint16_t id, unsigned x, unsigned y) {
    const auto ground = [](unsigned tx, unsigned ty) {
        const float pos[3] = {float(32 * tx + 16), 0.0f, float(32 * ty + 16)};
        return Fn<HeightFn>(Field_GetGroundHeightAtWorld_addr)(pos, 0);
    };
    if (!IsBridge(id)) return ground(x, y);
    // 橋の高さは村の中で一定。村の川底で一番多い高さ（橋を架ける川の段）に、ゲームの持ち上げを足す。村ごとに 1 回数える。
    static float height = 0;
    const auto room = reinterpret_cast<const std::uint32_t *>(g_RoomDataTable_addr)[0];
    if (room && room == counted_room) return height;
    unsigned counts[HeightSlots] = {};
    for (int ty = 0; ty < FieldTilesY; ++ty)
        for (int tx = 0; tx < FieldTilesX; ++tx) {
            const float pos[3] = {float(32 * tx + 16), 0.0f, float(32 * ty + 16)};
            if (Fn<WaterKindFn>(FieldAttr_WaterKind_addr)(Fn<AttrAtFn>(Field_GetAttrAt_addr)(pos, 0)) != WaterRiver) continue;
            const int level = int(Fn<HeightFn>(Field_GetGroundHeightAtWorld_addr)(pos, 0) / 8.0f + 0.5f);
            if (level >= 0 && level < int(HeightSlots)) ++counts[level];
        }
    unsigned best = HeightSlots;
    for (unsigned i = 0; i < HeightSlots; ++i)
        if (counts[i] && (best == HeightSlots || counts[i] > counts[best])) best = i;
    if (best == HeightSlots) return ground(x, y); // 村に川が無い
    counted_room = room;
    height = float(best * 8u) + Global<g_BsStrcBridgeSpawnLift_t>(g_BsStrcBridgeSpawnLift_addr);
    return height;
}

void SetBeforeVisualChange(void (*clear)()) { before_visual_change = clear; }

Outcome Place(std::uint16_t id, unsigned x, unsigned y) {
    if (move_wait.active) return Fail(Result::Busy);
    if (!rules::IsBuilding(id)) return Fail(Result::InvalidId);
    std::uintptr_t data;
    float stay[3];
    if (const auto r = Ready(data, stay); r != Result::Ok) return Fail(r);
    if (rules::IsDesignStand(id) && FreeStand(data) < 0) return Fail(Result::NoFreeStand);
    const auto slots = SlotsOf(data);
    if (!rules::HasFreeSlot(slots)) return Fail(Result::NoFreeSlot);
    // ゲームが部屋を読み込む時に枠へ入りきらない種類数にはしない（入りきらないとゲーム自身の読み込みが落ちる）。
    if (rules::UsesSharedPool(ProfileOf(id))) {
        if (rules::SharedKinds(slots, id, ProfileOf) > rules::MaxSharedKinds) return Fail(Result::TooManyKinds);
    } else if (!ParentRoom()) {
        // 役場・店などは 1 棟ごとに親ヒープから借りる。読み直しても量は同じなので、読み直しには逃がせない。
        return Fail(Result::NoHeapRoom);
    }
    unsigned a = 0, b = 0;
    rules::CountMapPools(slots, a, b);
    a += rules::MapPool(id) == 'A';
    b += rules::MapPool(id) == 'B';
    if (rules::MapWouldCrash(a, b)) return Fail(Result::MapLimit);
    Fn<PlaceFn>(vc_PLACEBUILDING_addr)(x, y, id); // 足元の属性・表・占有はゲームが書く
    if (rules::IsDesignStand(id)) StandPlace(data, x, y);
    ReloadWhy why = ReloadWhy::None;
    if (!SpawnVisual(id, x, y, why)) return Reloaded(stay, why);
    RefreshItems(x, y);
    Outcome o;
    o.map = RefreshMap(data);
    return o;
}

Outcome Remove(unsigned index) {
    if (move_wait.active) return Fail(Result::Busy);
    if (index >= Slots) return Fail(Result::NoSelection);
    std::uintptr_t data;
    float stay[3];
    if (const auto r = Ready(data, stay); r != Result::Ok) return Fail(r);
    auto *slot = SlotAt(data, index);
    if (!rules::IsBuilding(slot->id)) return Fail(Result::EmptySlot);
    ClearHighlight(); // 光らせている材質は実体と一緒に消えるので先に戻す
    const Slot old = *slot;
    if (rules::IsDesignStand(old.id)) StandRemove(data, old.x, old.y);
    *slot = {EmptyId, 0, 0};
    if (At<std::uint8_t>(data, CountOffset)) --At<std::uint8_t>(data, CountOffset);
    RebuildCollision(); // 表を書き換えただけでは古い場所の属性と占有が残る
    ReloadWhy why = ReloadWhy::None;
    if (!KillVisual(old.id, old.x, old.y, why)) return Reloaded(stay, why);
    RefreshItems(old.x, old.y);
    Outcome o;
    o.map = RefreshMap(data);
    return o;
}

Outcome Move(unsigned index, unsigned x, unsigned y) {
    if (move_wait.active) return Fail(Result::Busy);
    if (index >= Slots) return Fail(Result::NoSelection);
    std::uintptr_t data;
    float stay[3];
    if (const auto r = Ready(data, stay); r != Result::Ok) return Fail(r);
    auto *slot = SlotAt(data, index);
    if (!rules::IsBuilding(slot->id)) return Fail(Result::EmptySlot);
    const Slot old = *slot;
    {
        // 地図に載るのはマス x が 16 以上の物だけなので、内側へ動かすと地図のアイコンが増える。動かした後で数える。
        Slot after[Slots];
        const auto slots = SlotsOf(data);
        for (unsigned i = 0; i < Slots; ++i) after[i] = slots[i];
        after[index].x = std::uint8_t(x);
        after[index].y = std::uint8_t(y);
        unsigned a = 0, b = 0;
        rules::CountMapPools(after, a, b);
        if (rules::MapWouldCrash(a, b)) return Fail(Result::MapLimit);
    }
    ClearHighlight();
    if (rules::IsDesignStand(old.id)) StandMove(data, old.x, old.y, x, y);
    slot->x = std::uint8_t(x);
    slot->y = std::uint8_t(y);
    RebuildCollision();
    ReloadWhy why = ReloadWhy::None;
    if (!KillVisual(old.id, old.x, old.y, why)) return Reloaded(stay, why);
    if (!SpawnVisual(old.id, x, y, why)) {
        // 古い実体は削除を要求しただけで、メモリは後のフレームで返る。メモリの余裕で断られた時は、
        // 空きが戻るまで数フレーム待って置き直す。待っても足りなければ、その時だけ読み直す。
        if (why == ReloadWhy::ParentHeapLow || why == ReloadWhy::SharedPoolFull) {
            move_wait = {true, old.id, old.x, old.y, std::uint8_t(x), std::uint8_t(y), 0, {stay[0], stay[1], stay[2]}};
            Outcome o;
            o.pending = true;
            return o;
        }
        return Reloaded(stay, why);
    }
    return FinishMove(data, old.x, old.y, x, y);
}

Outcome Rebuild() {
    if (move_wait.active) return Fail(Result::Busy);
    if (!InVillage()) return Fail(Result::NotInVillage);
    RebuildCollision(); // 作り直した直後から効く。見た目は変わらないので読み直さない
    return {};
}

bool Pending() { return move_wait.active; }

Outcome Step() {
    if (!move_wait.active) return {};
    // 待ちの間に村の外へ出た（部屋が替わった）時は、置き直しも読み直しもせずに手を引く。
    // 建物表は書き換え済みなので、次に村を読み込んだ時に新しい位置で出る。
    if (!InVillage() || !Data()) {
        move_wait.active = false;
        return Fail(Result::NotInVillage);
    }
    ++move_wait.frames;
    ReloadWhy why = ReloadWhy::None;
    if (SpawnVisual(move_wait.id, move_wait.x, move_wait.y, why)) {
        move_wait.active = false;
        return FinishMove(Data(), move_wait.old_x, move_wait.old_y, move_wait.x, move_wait.y);
    }
    const bool memory = why == ReloadWhy::ParentHeapLow || why == ReloadWhy::SharedPoolFull;
    if (memory && move_wait.frames < MoveWaitFrames) {
        Outcome o;
        o.pending = true;
        return o;
    }
    move_wait.active = false;
    return Reloaded(move_wait.stay, why);
}
} // namespace gohan::game::town
