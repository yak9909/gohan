#include "game/model_preview.hpp"
#ifdef GOHAN_DEV
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <algorithm>

namespace gohan::game::model_preview {
namespace {
using namespace generated;
using Address = std::uintptr_t;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
template <class T> T &At(Address base, std::uint32_t offset) { return *reinterpret_cast<T *>(base + offset); }
constexpr Address SetPlace = 0x004EA070;       // 頂点と画像の置き場所を決める
constexpr Address SetRenderLayer = 0x00317BD0; // 材質が使う光の組を決める
constexpr std::uint32_t InPlace = 0x10000;     // 読んだ場所のまま使う（VRAM を借りない。ゲームは VRAM が足りない時を調べない）
constexpr int CatalogLights = 2, MenuScene = 1;
constexpr Address SharedLuts[] = {0x00A123BC, 0x00AA91A0};
constexpr CodeCheck Checks[] = {{SetPlace, 32, 0xB3F9991A}, {SetRenderLayer, 32, 0xF0099F59}, {G3dResHolder_RequestLoad_addr, 32, 0xC4EE097E},
                                {G3dResHolder_Setup_addr, 32, 0x44563AA5}, {ModelInstance_Create_addr, 32, 0xA16CFA97}, {Scene_SubmitNode_addr, 32, 0xAB4125FB}};
constexpr std::uint32_t KeepFree = 256 * 1024, HeapExtra = 12 * 1024; // ほかの物のために残す分 / 置き場そのものと端数の分
constexpr unsigned QuietFrames = 4; // 出すのをやめてから返すまで。描いている途中の参照を残さない
constexpr std::uint16_t TurnStep = 256; // 1 フレームに回る角度。ゲームのカタログの家具と同じ

struct alignas(32) State {
    alignas(32) std::uint32_t resource[66]{};
    alignas(32) std::uint32_t instance[4]{};
    alignas(8) std::uint32_t allocator[4]{};
    Bounds bounds;
    std::uint16_t angle = 0;
    unsigned quiet = 0;
    bool constructed = false, built = false, dropping = false;
};
State state;
bool ready = false, held = false;

void Release() {
    if (state.instance[1]) reinterpret_cast<void (*)(void *)>(ModelInstance_Destroy_addr)(state.instance);
    if (state.constructed) reinterpret_cast<void (*)(void *)>(G3dResHolder_Dtor_addr)(state.resource);
    if (state.allocator[1]) reinterpret_cast<void (*)(void *)>(HeapAllocator_DestroyHeap_addr)(state.allocator);
    state = {};
    held = false;
}
Address FirstModel(Address file) {
    const auto dictionary = file + 0x20 + At<const std::uint32_t>(file, 0x20), value = dictionary + 0x1C + 12;
    return value + At<const std::uint32_t>(value, 0);
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
bool Empty() { return !held; }
Outcome Build(const item_model::Model &model) {
    if (!ready || held || model.report.problem || !model.file) return Outcome::Failed;
    const auto parent = At<const std::uint32_t>(g_ParentHeap_addr, 0);
    if (!memory::IsHeapPointer(parent) || At<const std::uint32_t>(parent, 0) != vtbl_sead_ExpHeap_addr) return Outcome::NoRoom;
    const auto bytes = (std::uint32_t(model.file.size) + model.report.need + HeapExtra + 127) & ~127u;
    if (reinterpret_cast<std::uint32_t (*)(void *, int)>(sead_ExpHeap_getMaxAllocatableSize_addr)(reinterpret_cast<void *>(parent), 128) < bytes + KeepFree) return Outcome::NoRoom;
    state = {};
    held = true;
    state.bounds = Measure(model.file.data.get(), model.file.size);
    static char name[] = "gohan ModelPreview", path[] = "gohan";
    const std::array<Address, 2> safe_name{sead_SafeStringBase_char_vtable, reinterpret_cast<Address>(name)}, safe_path{sead_SafeStringBase_char_vtable, reinterpret_cast<Address>(path)};
    reinterpret_cast<void (*)(void *)>(HeapAllocator_Ctor_addr)(state.allocator);
    if (reinterpret_cast<int (*)(void *, std::uint32_t, void *, const void *, int, std::uint32_t)>(Heap_CreateNamed_0_addr)(state.allocator, bytes, reinterpret_cast<void *>(parent), safe_name.data(), 1, 0) != 1 ||
        !memory::IsHeapPointer(state.allocator[1])) { Release(); return Outcome::NoRoom; }
    reinterpret_cast<void (*)(void *)>(G3dResHolder_Ctor_addr)(state.resource);
    state.constructed = true;
    const auto holder = reinterpret_cast<Address>(state.resource);
    if (!item_model::Fill(holder, state.allocator[1], model.file)) { Release(); return Outcome::NoRoom; }
    // 読み終わっているので、頼むとすぐ済んで、入れ物に中身の番地が入る。
    if (reinterpret_cast<int (*)(void *, const void *, void *, int)>(G3dResHolder_RequestLoad_addr)(state.resource, safe_path.data(), reinterpret_cast<void *>(state.allocator[1]), 128) != 1 ||
        !state.resource[2]) { Release(); return Outcome::Failed; }
    reinterpret_cast<int (*)(Address, std::uint32_t, std::uint32_t, std::uint32_t)>(SetPlace)(holder, InPlace, InPlace, InPlace);
    const auto setup = reinterpret_cast<int (*)(void *, void *, Address, int)>(G3dResHolder_Setup_addr);
    for (const auto lut : SharedLuts) if (memory::Readable(At<const std::uint32_t>(lut, 8), 0x20)) setup(state.resource, state.allocator, lut, 1);
    setup(state.resource, state.allocator, 0, 1);
    const auto first = FirstModel(state.resource[2]);
    reinterpret_cast<int (*)(Address, int)>(SetRenderLayer)(first, CatalogLights);
    reinterpret_cast<void (*)(void *)>(g3d_SkeletalModel_Ctor_addr)(state.instance);
    const int made = reinterpret_cast<int (*)(void *, void *, void *, void *, std::uint32_t, std::uint32_t, std::uint32_t)>(ModelInstance_Create_addr)(
        state.instance, reinterpret_cast<void *>(first), state.allocator, state.allocator, 0, 1, 1);
    // メモリが足りない時も 1 を返し、材質の書き出し役（+0x1EC）が無いまま残る。それを描くと落ちる。
    constexpr std::uint32_t MaterialWriter = 0x1EC;
    if (made != 1 || !memory::IsHeapPointer(state.instance[1]) || !memory::IsHeapPointer(At<const std::uint32_t>(state.instance[1], MaterialWriter))) { Release(); return Outcome::Failed; }
    state.built = true;
    return Outcome::Ok;
}
void Drop() { if (held) state.dropping = true; }
void Step(bool visible) {
    if (!held) return;
    if (state.dropping) { if (++state.quiet > QuietFrames) Release(); return; }
    if (!visible || !state.built) return;
    alignas(8) const auto matrix = Turn(state.bounds, state.angle);
    state.angle = std::uint16_t(state.angle + TurnStep);
    reinterpret_cast<void (*)(void *, const float *)>(TransformNodeHolder_SetMatrix3x4_addr)(state.instance, matrix.data());
    reinterpret_cast<void (*)(void *)>(TransformNodeHolder_UpdateWorldAndSkeleton_addr)(state.instance);
    CALL(Scene_SubmitNode)(state.instance, MenuScene); // 毎フレーム出し直さないと描かれない
}
void Shutdown() {
    ready = false; // 持っている物は残す。終わる時は、ゲームの置き場ごと消える
}
#undef CALL
} // namespace gohan::game::model_preview
#endif
