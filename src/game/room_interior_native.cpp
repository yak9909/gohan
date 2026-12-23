#include "game/room_interior.hpp"
#include "game/furniture_actor.hpp"
#include "game/hook_batch.hpp"
#include "game/indoor_module.hpp"
#include "game/room_catalog.hpp"
#include "game/room_place.hpp"

namespace gohan::game::room_interior {
namespace {
using namespace generated;
namespace module = indoor_module;
namespace layout = room_layout;
using furniture_actor::Actor;
using NativeRecord = AcnlFurniturePlacementRecord_F016;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(sizeof(NativeRecord) == 12 && offsetof(NativeRecord, requestKind) == 8);
// 部屋の保存データの中。
constexpr unsigned RoomWallVariant = 32, RoomFloorVariant = 33, RoomWallpaper = 754, RoomFlooring = 758;
constexpr unsigned CategoryWall = 3, CategoryFloor = 4; // 品の種類
// 模様替えの画面の中のチップ（下画面の家具の絵）。
constexpr unsigned Chips = 1176, ChipBytes = 1120, ChipCount = 112, ChipInUse = 1117;

template <class T> T &At(std::uintptr_t base, unsigned offset) { return *reinterpret_cast<T *>(base + offset); }
std::uintptr_t Scene() { return *reinterpret_cast<const std::uintptr_t *>(g_FgobjProc_addr); }
std::uint8_t Room() { return *reinterpret_cast<const g_CurrentRoomId_t *>(g_CurrentRoomId_addr); }

bool IsSurface(const layout::Item &item, unsigned category) { // マイデザインも貼れる
    const auto *native = furniture_actor::Native(item);
    return CALL(Item_GetParamCategory)(native) == category || CALL(Item_IsCustomDesign)(native);
}
bool GetShape(const layout::Record &r, layout::Shape &out) {
    const auto *item = furniture_actor::Native(r.item);
    const auto *param = CALL(ItemParam_GetRecord)(item);
    if (!param || !CALL(ItemParam_HasFurnitureActorFamily)(param)) return false;
    out.wall = CALL(ItemParam_IsWallMountedFurniture)(param) != 0;
    out.supports = CALL(FurnitureItem_CanSupportFurniture)(item) != 0;
    alignas(8) AcnlFurnitureFootprint_F016 footprint{};
    CALL(FurnitureFootprint_Init)(&footprint, item, r.rotation);
    out.count = CALL(FurnitureFootprint_GetCellCount)(&footprint);
    if (!out.count || out.count > layout::MaxCells) return false;
    for (unsigned i = 0; i < out.count; ++i) {
        const int *offset = CALL(FurnitureFootprint_GetCellOffset)(&footprint, i);
        if (!offset) return false;
        out.x[i] = r.x + offset[0];
        out.z[i] = r.z + offset[1];
    }
    return true;
}
bool IsNativeWall(int x, int z, unsigned rotation) {
    constexpr std::uint8_t Rotation[5] = {255, 2, 3, 0, 1}; // 壁の面の番号 1〜4 に付く家具の向き
    const unsigned side = CALL(Field_GetWallPlacementSideAtCell)(x, z, 0);
    return side < 5 && Rotation[side] == rotation;
}

class Native {
  public:
    bool Begin() {
        if (room_place::Busy() || room_catalog::Busy()) return false;
        data_ = room_place::OfflineRoomData();
        if (!data_ || !room_place::HasBothSurfaces()) return false;
        scene_ = Scene();
        room_ = Room();
        editor_ = module::EditorOpen() ? module::Editor() : 0;
        if (!scene_ || (module::Editor() && !editor_) || (editor_ && !module::EditorIdle())) return false;
        unsigned count;
        if (!Furniture(count, true)) return false;
        CALL(Room_GetInteriorCellBounds)(&bounds_.min_x, &bounds_.min_z, &bounds_.max_x, &bounds_.max_z);
        return !editor_ || module::Freeze();
    }
    bool Same() {
        if (Scene() != scene_ || Room() != room_ || room_place::OfflineRoomData() != data_) return false;
        return editor_ ? module::Frozen() && module::Editor() == editor_ : !module::Editor();
    }
    void End() { module::Unfreeze(); }
    bool Capture(Snapshot &s) {
        s = {};
        s.bounds = bounds_;
        s.wallpaper = At<const layout::Item>(data_, RoomWallpaper);
        s.flooring = At<const layout::Item>(data_, RoomFlooring);
        s.wall_variant = At<const std::uint8_t>(data_, RoomWallVariant);
        s.floor_variant = At<const std::uint8_t>(data_, RoomFloorVariant);
        if (!CheckSurfaces(s)) return false;
        for (unsigned layer = 0; layer < layout::Layers; ++layer)
            for (unsigned z = 0; z < layout::MapSize; ++z)
                for (unsigned x = 0; x < layout::MapSize; ++x) {
                    const auto *item = furniture_actor::At(int(x), int(z), layer);
                    if (!item) continue;
                    if (s.count >= layout::MaxFurniture) return false;
                    s.records[s.count++] = {{item->id, std::uint16_t(item->flags & 0x3FFF)}, std::uint8_t(x), std::uint8_t(z),
                                            std::uint8_t(item->flags >> 14), std::uint8_t(layer), 0};
                }
        unsigned count;
        if (!Furniture(count, true) || count != s.count) return false;
        layout::Seal(s);
        Plan plan;
        return MakePlan(s, plan); // 写しから元へ戻せる事も、ここで確かめる
    }
    bool CheckSurfaces(const Snapshot &s) { return IsSurface(s.wallpaper, CategoryWall) && IsSurface(s.flooring, CategoryFloor); }
    bool SameSize(const Snapshot &s) { return s.bounds == bounds_; }
    bool MakePlan(const Snapshot &s, Plan &plan) { return layout::MakePlan(s, bounds_, GetShape, IsNativeWall, plan); }
    bool Furniture(unsigned &count, bool ready) {
        count = 0;
        return EachActor([&](Actor *actor) {
            ++count;
            return !ready || furniture_actor::Ready(actor);
        });
    }
    bool RemoveAll() {
        // 親子を全部外してから片付ける。
        EachChip([](std::uintptr_t code, std::uintptr_t chip) { if (InUse(chip)) Run(code + module::editor_code::ChipUnlink, chip); });
        EachChip([](std::uintptr_t code, std::uintptr_t chip) { if (InUse(chip)) Run(code + module::editor_code::ChipRelease, chip); });
        // 全部確かめてから消し始める。
        const bool known = EachActor([](Actor *actor) {
            const auto address = reinterpret_cast<std::uintptr_t>(actor);
            return memory::IsHeapPointer(address) && memory::Readable(address, sizeof(Actor));
        });
        return known && EachActor([](Actor *actor) {
            if (!actor->destroyRequested) CALL(AcFtr_ChangeState)(actor, FtrStateDestroyImmediately_F016);
            return true;
        });
    }
    void ResetChips() {
        EachChip([](std::uintptr_t code, std::uintptr_t chip) {
            Run(code + module::editor_code::ChipConstruct, chip);
            Run(code + module::editor_code::ChipInit, chip);
        });
    }
    bool Spawn(const layout::Record &r) {
        alignas(8) NativeRecord record{};
        if (CALL(Room_TryPutFurnitureAt)(&record, r.x, r.z, r.rotation, furniture_actor::Native(r.item), r.layer, -1, -1, 0, 0)) return false;
        record.requestKind = 0; // 部屋に入った時と同じ出し方（置く動きを付けない）
        record.reserved[0] = record.reserved[1] = record.reserved[2] = 0;
        return CALL(BsFtrMgr_SpawnFromRecord)(&record) != nullptr;
    }
    void Finish(const Snapshot &s) {
        auto *data = reinterpret_cast<void *>(data_);
        CALL(RoomData_SetWallpaper)(data, furniture_actor::Native(s.wallpaper));
        CALL(RoomData_SetFlooring)(data, furniture_actor::Native(s.flooring));
        At<std::uint8_t>(data_, RoomWallVariant) = s.wall_variant;
        At<std::uint8_t>(data_, RoomFloorVariant) = s.floor_variant;
        if (!editor_) return;
        Run(module::Base() + module::editor_code::CreateChips, editor_);
        EachChip([](std::uintptr_t code, std::uintptr_t chip) { if (InUse(chip)) Run(code + module::editor_code::ChipRestoreRoot, chip); });
        room_place::RecountChips();
    }

  private:
    static bool InUse(std::uintptr_t chip) { return At<const std::uint8_t>(chip, ChipInUse) != 0; }
    static void Run(std::uintptr_t function, std::uintptr_t object) { reinterpret_cast<void (*)(std::uintptr_t)>(function)(object); }
    template <class F> void EachChip(F f) {
        if (!editor_) return;
        const auto code = module::Base();
        for (unsigned i = 0; i < ChipCount; ++i) f(code, editor_ + Chips + ChipBytes * i);
    }
    // f が false を返すか、表を読めなければ false。
    template <class F> static bool EachActor(F f) {
        auto **table = CALL(FtrObjectTable_GetCurrent)();
        const unsigned capacity = CALL(Room_GetFurnitureActorCapacity)(Room());
        if (!table || !capacity || capacity > layout::MaxFurniture) return false;
        for (unsigned i = 0; i < capacity; ++i) if (table[i] && !f(table[i])) return false;
        return true;
    }
    std::uintptr_t scene_ = 0, data_ = 0, editor_ = 0;
    std::uint8_t room_ = 0;
    layout::Bounds bounds_{};
} native;
Session<Native> session(native);
bool wired = false;
#define CHECK(n) {RoomInteriorCall##n##_addr, RoomInteriorCall##n##_len, RoomInteriorCall##n##_crc32}
const CodeCheck checks[] = {CHECK(0), CHECK(1), CHECK(2), CHECK(3), CHECK(4), CHECK(5), CHECK(6), CHECK(7), CHECK(8), CHECK(9), CHECK(10)};
#undef CHECK
#undef CALL
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    if (room_place::Wire() != Result::Ok || !VerifyNative(checks)) return Result::Unsupported;
    wired = true;
    return Result::Ok;
}
bool Start(Kind kind, const Snapshot *target) { return wired && session.Start(kind, target); }
bool Busy() { return session.Busy(); }
End Step() { return session.Step(); }
Ask TakeAsk() { return session.TakeAsk(); }
void Answer(bool ok) { session.Answer(ok); }
const Snapshot &Before() { return session.Before(); }
unsigned Clipped() { return session.Clipped(); }
void Shutdown() {
    session.Abort();
    wired = false;
}
} // namespace gohan::game::room_interior
