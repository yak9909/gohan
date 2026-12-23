#include "game/room_place.hpp"
#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/heap.hpp"
#include "game/hook_batch.hpp"
#include "game/indoor_module.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/room_place_rules.hpp"
#include <cstddef>

namespace gohan::game::room_place {
namespace {
using namespace generated;
namespace module = indoor_module;
using Furniture = AcnlFurnitureLifecyclePrefix_F016;
using Record = AcnlFurniturePlacementRecord_F016;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(sizeof(Record) == 12 && offsetof(Record, rotation) == 6);
static_assert(offsetof(Furniture, destroyRequested) == 15 && offsetof(Furniture, createFlags) == 0x66 &&
              offsetof(Furniture, currentLayer) == 1972);
static_assert(offsetof(T022_RoomViewSurfacePrefix, floorModel) == 0x3834 &&
              offsetof(T022_RoomViewSurfacePrefix, wallParts) + offsetof(T022_RoomWallPartPrefix, model) == 0x3AE8 &&
              sizeof(T022_RoomWallPartPrefix) == 0x40);
// プレイヤーの実体の中。
constexpr unsigned PlayerPosition = 0x14, PlayerAngle = 46;
// 家具の実体の中（型に無い欄）: 下画面の絵の基準の行列、載っている家具の番号（-1 = 床か壁）。
constexpr unsigned ActorAnchor = 1352, ActorParent = 1548;
constexpr std::uint8_t CreateDone = 2;
constexpr unsigned RecordActor = 4;
// 画面の本体の中: チップの並び、チップの資源。
constexpr unsigned Chips = 1176, ChipBytes = 1120, ChipCount = 112, ChipRecord = 1032, ChipInUse = 1117, ChipResource = 0x4C;
constexpr unsigned WaitLimit = 600; // 20 秒待っても家具の準備が済まなければ、チップを諦める
constexpr int SurfaceWall = 3, SurfaceFloor = 4; // 品の種類
constexpr unsigned RoomWallVariant = 32, RoomFloorVariant = 33; // 部屋の保存データの中
constexpr std::uint32_t SoundWall = 0x0100094E, SoundFloor = 0x0100094F;
// 通信の管理役の中: 自分の番号と、つながっている相手のビット。
constexpr unsigned NetOwn = 78440, NetPeers = 78444;

bool wired = false;
struct Origin { // 部屋で最後に見えた、プレイヤーのマスと向き
    std::uintptr_t scene = 0;
    std::uint8_t room = 0;
    int x = 0, z = 0, rotation = 0;
    bool valid = false;
} origin;
std::uintptr_t chip_editor = 0;
unsigned chip_next = 0; // まだ一度も使われていない初めの枠。片付いた枠は使い直せない
struct Waiting {
    Furniture *actor = nullptr;
    std::uintptr_t editor = 0;
    unsigned frames = 0;
} waiting;

template <class T> T &At(std::uintptr_t base, unsigned offset) { return *reinterpret_cast<T *>(base + offset); }
std::uintptr_t Scene() { return *reinterpret_cast<const std::uintptr_t *>(g_FgobjProc_addr); }
std::uint8_t Room() { return *reinterpret_cast<const g_CurrentRoomId_t *>(g_CurrentRoomId_addr); }
std::uintptr_t Chip(std::uintptr_t editor, unsigned index) { return editor + Chips + ChipBytes * index; }
bool InUse(std::uintptr_t chip) { return At<const std::uint8_t>(chip, ChipInUse) != 0; }

// ---- 床と壁掛けの置き場所 ----
bool Try(Record &record, const ItemID &item, int x, int z, unsigned rotation, bool player_present) {
    if (x < 0 || z < 0) return false;
    record = {};
    // プレイヤーの実体がある時だけ、重なりと壁の前の向きも見てもらう（負のマスを渡すと省かれる）。
    return CALL(Room_TryPutFurnitureAt)(&record, x, z, rotation, &item, 0, player_present ? origin.x : -1,
                                        player_present ? origin.z : -1, origin.rotation, 0) == 0;
}
// 4 つの壁のうち、今のカメラから見えている壁（薄れていない壁）。
unsigned VisibleWalls() {
    const auto camera = reinterpret_cast<std::uintptr_t>(*reinterpret_cast<vc_CAMERA1_t *>(vc_CAMERA1_addr));
    if (!memory::IsHeapPointer(camera) || !memory::Readable(camera + 0x50, 0x1C)) return 0;
    constexpr unsigned WallAlpha[4] = {0x68, 0x60, 0x58, 0x50}; // 家具の向き 0〜3 の壁の濃さ
    unsigned walls = 0;
    for (unsigned i = 0; i < 4; ++i)
        if (At<const float>(camera, WallAlpha[i]) > 0.0f) walls |= 1u << i;
    return walls;
}

// ---- 壁と床 ----
// 今の部屋の保存データ。自分の部屋でなければ 0。家の外観の種類は見ない。
std::uintptr_t OwnRoomData() {
    const int room = Room();
    const unsigned player = CALL(vc_PLAYER_2_PPOFFSET)(4); // 4 = 自分
    if (player >= 4) return 0;
    if (CALL(Room_HasFlags)(0x80, room)) {
        if (unsigned(CALL(Room_GetHouseOwnerPlayerIndex)(room)) != player) return 0;
    } else if (!CALL(Room_IsCurrentPlayerOwnerOfRoom2000)(room)) return 0;
    const auto data = reinterpret_cast<std::uintptr_t>(CALL(Room_GetSaveRoomData)(room));
    return memory::IsHeapPointer(data) ? data : 0;
}
bool Offline() {
    if (CALL(NetGame_GetFlag132AD)()) return false;
    const auto net = reinterpret_cast<std::uintptr_t>(*reinterpret_cast<g_NetGameMgrPtr_t *>(g_NetGameMgrPtr_addr));
    if (!memory::IsHeapPointer(net) || !memory::Readable(net + NetOwn, 8)) return false;
    const unsigned own = At<const std::uint8_t>(net, NetOwn), peers = At<const std::uint8_t>(net, NetPeers) & 0xFu;
    return !peers || (own < 4 && !(peers & ~(1u << own)));
}
bool HasMaterial(const T022_ModelHolderPrefix &holder, const char *name) {
    if (!memory::IsHeapPointer(holder.node)) return false;
    const std::uintptr_t model = CALL(ModelInstance_GetModelNode)(&holder);
    if (!memory::IsHeapPointer(model) || !memory::Readable(model + 8, 4)) return false;
    const unsigned resource = At<const unsigned>(model, 8);
    return memory::Readable(resource, 4) && CALL(ResModel_FindMaterialByName)(&resource, name) != 0;
}
// 今出ている部屋のモデルに、貼り替えで変わる壁・床の材質があるか。
bool HasSurface(bool floor) {
    const auto *view = *reinterpret_cast<g_BsCharRoomViewMgr_t *>(g_BsCharRoomViewMgr_addr);
    const auto address = reinterpret_cast<std::uintptr_t>(view);
    if (!memory::IsHeapPointer(address) || !memory::Readable(address, sizeof(*view)) || view->vtable != BsCharRoomViewMgr_vtable)
        return false;
    if (floor) return HasMaterial(view->floorModel, "m_carpet");
    for (const auto &part : view->wallParts) if (HasMaterial(part.model, "m_wall")) return true;
    return false;
}

void StepChip();

#define CHECK(n) {RoomPlaceCall##n##_addr, RoomPlaceCall##n##_len, RoomPlaceCall##n##_crc32}
const CodeCheck checks[] = {CHECK(0), CHECK(1), CHECK(2), CHECK(3), CHECK(4), CHECK(5), CHECK(6), CHECK(7), CHECK(8),
                            CHECK(9), CHECK(10), CHECK(11), CHECK(12), CHECK(13), CHECK(14), CHECK(15), CHECK(16)};
#undef CHECK
} // namespace

Result Wire() {
    if (!wired && !VerifyNative(checks)) return Result::Unsupported;
    wired = true;
    return Result::Ok;
}
namespace {
void TrackPlayer() {
    if (Scene() != origin.scene || Room() != origin.room) origin = {Scene(), Room()};
    if (!origin.scene || !module::Base()) return; // 家の中だけ
    if (origin.valid && module::EditorOpen()) return; // 隠れた後の位置で上書きしない
    const auto actor = reinterpret_cast<std::uintptr_t>(player::LocalActor());
    if (!actor) return;
    CALL(Field_WorldToCellXZ)(&origin.x, &origin.z, &At<const float>(actor, PlayerPosition));
    // 体の向き（0x10000 で 1 周）を、近い 90 度に丸める。
    origin.rotation = int(((At<const std::uint16_t>(actor, PlayerAngle) >> 12) + 2u) >> 2 & 3u);
    origin.valid = true;
}
void TrackChips() {
    const auto editor = module::EditorOpen() ? module::Editor() : 0; // 閉じたら、同じ番地で開き直しても数え直す
    if (editor && editor != chip_editor && !module::EditorNeutral()) return; // ゲームがチップを作り終えてから
    if (editor == chip_editor) return;
    chip_editor = editor;
    chip_next = 0;
    if (!editor) return;
    for (unsigned i = 0; i < ChipCount; ++i) if (InUse(Chip(editor, i))) chip_next = i + 1;
}
} // namespace
bool HeapRoom() { return heap::Measure(heap::Kind::Resource, 0x80).Allows(HeapReserve, HeapReserve); }

namespace {
// 家具の空き・チップの枠・ヒープが足りているか。
bool CanPlace(std::uintptr_t editor) {
    if (!wired || Busy() || !editor || !module::EditorNeutral() || !HeapRoom()) return false;
    // チップの枠が無いのに出すと、下画面で掴めない家具が残る。先に確かめる。
    TrackChips();
    if (chip_next >= ChipCount || InUse(Chip(editor, chip_next))) return false;
    auto **table = CALL(FtrObjectTable_GetCurrent)();
    return table && CALL(FtrObjectTable_CountFreeSlots)(table) > 0; // 家具は 1 部屋 48 個まで
}
rules::Bounds RoomBounds() {
    rules::Bounds bounds{};
    CALL(Room_GetInteriorCellBounds)(&bounds.min_x, &bounds.min_z, &bounds.max_x, &bounds.max_z);
    return bounds;
}
bool Spawn(const Record &record, std::uintptr_t editor) {
    auto *actor = static_cast<Furniture *>(CALL(BsFtrMgr_SpawnFromRecord)(&record));
    if (!actor) return false;
    waiting = {actor, editor, 0};
    StepChip(); // 準備がもう済んでいれば、このフレームからチップも出す
    return true;
}
} // namespace
bool Place(std::uint16_t id, bool wall) {
    const auto editor = module::Editor();
    if (!CanPlace(editor)) return false;
    if (!origin.valid || origin.scene != Scene() || origin.room != Room()) return false;
    const auto bounds = RoomBounds();
    const bool player_present = player::LocalActor() != nullptr;
    alignas(8) const ItemID item{id, 0};
    alignas(8) Record record{};
    const auto spot = wall
        ? rules::SearchWall(origin.x, origin.z, bounds, VisibleWalls(),
                            [&](int x, int z, unsigned rotation) { return Try(record, item, x, z, rotation, player_present); })
        : rules::SearchFloor(origin.x, origin.z, bounds, 2, [&](int x, int z) { return Try(record, item, x, z, 0, player_present); });
    return spot.found && Spawn(record, editor);
}
bool PlaceCopy(std::uint16_t id, std::uint16_t flags, unsigned rotation, int x, int z) {
    const auto editor = module::Editor();
    if (rotation > 3 || !CanPlace(editor)) return false;
    alignas(8) const ItemID item{id, std::uint16_t(flags & 0x3FFF)};
    const auto *param = CALL(ItemParam_GetRecord)(&item);
    if (!param) return false;
    const auto bounds = RoomBounds();
    alignas(8) Record record{};
    const auto spot = CALL(ItemParam_IsWallMountedFurniture)(param)
        ? rules::SearchWall(x, z, bounds, 1u << rotation,
                            [&](int cx, int cz, unsigned wall) { return wall == rotation && Try(record, item, cx, cz, wall, false); })
        : rules::SearchFloor(x, z, bounds, 2, [&](int cx, int cz) { return Try(record, item, cx, cz, rotation, false); });
    return spot.found && Spawn(record, editor);
}
void RecountChips() { chip_editor = 0; }
bool Busy() { return waiting.actor != nullptr; }
void Step() {
    if (!wired) return;
    TrackPlayer();
    TrackChips();
    StepChip();
}
namespace {
void StepChip() {
    if (!waiting.actor) return;
    const auto code = module::Base(), furniture = module::FurnitureBase(), editor = module::Editor();
    auto *actor = waiting.actor;
    const auto address = reinterpret_cast<std::uintptr_t>(actor);
    // 画面が閉じたら終わり（開き直せばゲームがチップを作る）。時間切れ・家具が先に消えた時も。
    if (!editor || editor != waiting.editor || !furniture || ++waiting.frames > WaitLimit ||
        (module::EditorNeutral() && (!memory::Readable(address, sizeof(Furniture)) || actor->destroyRequested))) {
        waiting = {};
        return;
    }
    if (!module::EditorIdle()) return;
    if (!(actor->createFlags & CreateDone)) return;
    // 家具の記録のうち、この家具を指す物。
    std::int16_t record = -1;
    std::uintptr_t entry = 0;
    for (std::int16_t i = 0; i < std::int16_t(ChipCount) && record < 0; ++i) {
        if (!reinterpret_cast<int (*)(const std::int16_t *)>(furniture + module::furniture_code::RecordIsAlive)(&i)) continue;
        entry = reinterpret_cast<std::uintptr_t (*)(const std::int16_t *)>(furniture + module::furniture_code::RecordGet)(&i);
        int index = At<const int>(entry, RecordActor);
        if (CALL(FtrActorRef_GetOrInvalidate)(&index) == actor) record = i;
    }
    if (record < 0) return;
    if (actor->currentLayer || At<const std::int16_t>(address, ActorParent) != -1) return; // 床か壁に直に置いた物だけ
    for (unsigned i = 0; i < ChipCount; ++i) { // 同じ番号を、片付け中のチップがまだ持っていたら待つ
        const auto chip = Chip(editor, i);
        if (InUse(chip) && At<const std::int16_t>(chip, ChipRecord) == record) return;
    }
    TrackChips();
    if (chip_next >= ChipCount || InUse(Chip(editor, chip_next))) {
        waiting = {};
        return;
    }
    if (!HeapRoom()) return; // チップの用意は、確保に失敗した時の戻りが無い。空くのを待つ
    const std::uint16_t no_turn = 0;
    CALL(AcFtr_BuildAnchorWorldMatrix)(actor, &At<float>(address, ActorAnchor), nullptr, &no_turn, 0);
    const auto chip = Chip(editor, chip_next++);
    reinterpret_cast<void (*)(std::uintptr_t, std::uintptr_t, std::uintptr_t)>(code + module::editor_code::ChipSetup)(
        chip, editor + ChipResource, entry);
    reinterpret_cast<void (*)(std::uintptr_t)>(code + module::editor_code::ChipRestoreRoot)(chip);
    waiting = {};
}
} // namespace

std::uintptr_t OfflineRoomData() { return wired && Offline() ? OwnRoomData() : 0; }
bool HasBothSurfaces() { return HasSurface(false) && HasSurface(true); }
bool SurfaceAvailable() { return wired && OwnRoomData() && (HasSurface(false) || HasSurface(true)); }
bool SetSurface(std::uint16_t id, bool floor) {
    alignas(8) const ItemID item{id, 0};
    const auto data = wired ? OwnRoomData() : 0;
    if (!data || !HasSurface(floor) || CALL(Item_GetParamCategory)(&item) != unsigned(floor ? SurfaceFloor : SurfaceWall)) return false;
    // ゲーム自身の貼り替え（音と通信も）。
    if (floor ? CALL(HouseRoom_SetFlooring)(&item, 1) : CALL(HouseRoom_SetWallpaper)(&item, 1)) return true;
    // 家の外観の種類で断られても、貼り替えられる部屋なら直に書く。通信中は相手に伝わらないのでしない。
    if (!Offline()) return false;
    auto *room = reinterpret_cast<void *>(data);
    if (floor) CALL(RoomData_SetFlooring)(room, &item);
    else CALL(RoomData_SetWallpaper)(room, &item);
    At<std::uint8_t>(data, floor ? RoomFloorVariant : RoomWallVariant) = 0;
    sound::Play(floor ? SoundFloor : SoundWall);
    return true;
}
#undef CALL
} // namespace gohan::game::room_place
