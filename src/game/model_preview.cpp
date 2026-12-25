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
// 骨のアニメ: 用意・組み立て・片付け・実体へ付ける・終わりで止めるか繰り返すか・付けた物を骨へ写す。
constexpr Address AnimCtor = 0x004EC1E4, BuildAnim = 0x004EBFFC, ReleaseAnim = 0x004EC194, BindAnim = 0x004ECD1C, SetAnimMode = 0x004EDBD0, EvaluateAnims = 0x004F00AC;
constexpr CodeCheck Checks[] = {{EvaluateAnims, 32, 0xFB506473}, {SetAnimMode, 32, 0x3BC2F9EE}, {AnimCtor, 32, 0xB719FD9F},
                                {BuildAnim, 32, 0xADB1AF5B}, {ReleaseAnim, 32, 0x5EE3A5E7}, {BindAnim, 32, 0x9DC2A57A},
                                {SetPlace, 32, 0xB3F9991A}, {SetRenderLayer, 32, 0xF0099F59}, {G3dResHolder_RequestLoad_addr, 32, 0xC4EE097E},
                                {G3dResHolder_Setup_addr, 32, 0x44563AA5}, {ModelInstance_Create_addr, 32, 0xA16CFA97}, {Scene_SubmitNode_addr, 32, 0xAB4125FB}};
constexpr std::uint32_t KeepFree = 256 * 1024, HeapExtra = 12 * 1024; // ほかの物のために残す分 / 置き場そのものと端数の分
constexpr unsigned QuietFrames = 4; // 出すのをやめてから返すまで。描いている途中の参照を残さない
constexpr std::uint32_t PoseExtra = 4 * 1024; // 傘の姿勢のアニメの分

struct alignas(32) Piece { // モデル 1 つ
    alignas(32) std::uint32_t resource[66]{};
    alignas(32) std::uint32_t instance[4]{};
    bool constructed = false;
};
struct alignas(32) State {
    Piece item, stand;
    alignas(8) std::uint32_t pose[16]{}; // 骨のアニメ
    alignas(8) std::uint32_t allocator[4]{};
    Bounds bounds;
    Stage stage = Stage::Plain;
    unsigned quiet = 0;
    bool posed = false, built = false, dropping = false;
};
State state;
bool ready = false, held = false;

void Release() {
    // ゲームの片付けと同じ順: アニメ、実体、中身。
    if (state.posed) reinterpret_cast<void (*)(void *)>(ReleaseAnim)(state.pose);
    for (auto *piece : {&state.stand, &state.item}) if (piece->instance[1]) reinterpret_cast<void (*)(void *)>(ModelInstance_Destroy_addr)(piece->instance);
    for (auto *piece : {&state.stand, &state.item}) if (piece->constructed) reinterpret_cast<void (*)(void *)>(G3dResHolder_Dtor_addr)(piece->resource);
    if (state.allocator[1]) reinterpret_cast<void (*)(void *)>(HeapAllocator_DestroyHeap_addr)(state.allocator);
    state = {};
    held = false;
}
Address FirstModel(Address file) {
    const auto dictionary = file + 0x20 + At<const std::uint32_t>(file, 0x20), value = dictionary + 0x1C + 12;
    return value + At<const std::uint32_t>(value, 0);
}
Outcome Make(Piece &piece, const item_model::Model &model) {
    static char path[] = "gohan";
    const std::array<Address, 2> safe_path{sead_SafeStringBase_char_vtable, reinterpret_cast<Address>(path)};
    reinterpret_cast<void (*)(void *)>(G3dResHolder_Ctor_addr)(piece.resource);
    piece.constructed = true;
    const auto holder = reinterpret_cast<Address>(piece.resource);
    if (!item_model::Fill(holder, state.allocator[1], model.file)) return Outcome::NoRoom;
    // 読み終わっているので、頼むとすぐ済んで、入れ物に中身の番地が入る。
    if (reinterpret_cast<int (*)(void *, const void *, void *, int)>(G3dResHolder_RequestLoad_addr)(piece.resource, safe_path.data(), reinterpret_cast<void *>(state.allocator[1]), 128) != 1 ||
        !piece.resource[2]) return Outcome::Failed;
    reinterpret_cast<int (*)(Address, std::uint32_t, std::uint32_t, std::uint32_t)>(SetPlace)(holder, InPlace, InPlace, InPlace);
    const auto setup = reinterpret_cast<int (*)(void *, void *, Address, int)>(G3dResHolder_Setup_addr);
    for (const auto lut : SharedLuts) if (memory::Readable(At<const std::uint32_t>(lut, 8), 0x20)) setup(piece.resource, state.allocator, lut, 1);
    setup(piece.resource, state.allocator, 0, 1);
    const auto first = FirstModel(piece.resource[2]);
    reinterpret_cast<int (*)(Address, int)>(SetRenderLayer)(first, CatalogLights);
    reinterpret_cast<void (*)(void *)>(g3d_SkeletalModel_Ctor_addr)(piece.instance);
    const int made = reinterpret_cast<int (*)(void *, void *, void *, void *, std::uint32_t, std::uint32_t, std::uint32_t)>(ModelInstance_Create_addr)(
        piece.instance, reinterpret_cast<void *>(first), state.allocator, state.allocator, 0, 1, 1);
    // メモリが足りない時も 1 を返し、材質の書き出し役（+0x1EC）が無いまま残る。それを描くと落ちる。
    constexpr std::uint32_t MaterialWriter = 0x1EC;
    return made == 1 && memory::IsHeapPointer(piece.instance[1]) && memory::IsHeapPointer(At<const std::uint32_t>(piece.instance[1], MaterialWriter)) ? Outcome::Ok : Outcome::Failed;
}
// 傘は、開いて地面に置いた姿勢を、1 コマの骨のアニメで持っている。1 度写せば、そのまま残る。
bool Pose() {
    constexpr std::uint32_t Animations = 0x68; // ファイルの中の、骨のアニメの辞書への相対
    const Address dictionary = state.item.resource[2] + Animations + At<const std::uint32_t>(state.item.resource[2], Animations), value = dictionary + 0x1C + 12;
    reinterpret_cast<void (*)(void *)>(AnimCtor)(state.pose);
    state.posed = true;
    if (!reinterpret_cast<int (*)(void *, void *, Address, void *, int)>(BuildAnim)(state.pose, state.item.instance, value + At<const std::uint32_t>(value, 0), state.allocator, 0) ||
        !memory::IsHeapPointer(state.pose[2])) return false;
    reinterpret_cast<void (*)(void *, int)>(SetAnimMode)(state.pose, 0);
    reinterpret_cast<void (*)(void *, void *)>(BindAnim)(state.item.instance, state.pose);
    reinterpret_cast<void (*)(void *)>(EvaluateAnims)(state.item.instance);
    return true;
}
void Submit(Piece &piece, const Matrix &matrix) {
    alignas(8) const auto place = matrix;
    reinterpret_cast<void (*)(void *, const float *)>(TransformNodeHolder_SetMatrix3x4_addr)(piece.instance, place.data());
    reinterpret_cast<void (*)(void *)>(TransformNodeHolder_UpdateWorldAndSkeleton_addr)(piece.instance);
    CALL(Scene_SubmitNode)(piece.instance, MenuScene); // 毎フレーム出し直さないと描かれない
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
bool Empty() { return !held; }
bool Showing() { return held && state.built && !state.dropping; }
Stage Shape() { return state.stage; }
Outcome Build(const item_model::Model &model, Stage stage, const item_model::Model *stand) {
    if (!ready || held || model.report.problem || !model.file) return Outcome::Failed;
    const auto parent = At<const std::uint32_t>(g_ParentHeap_addr, 0);
    if (!memory::IsHeapPointer(parent) || At<const std::uint32_t>(parent, 0) != vtbl_sead_ExpHeap_addr) return Outcome::NoRoom;
    if (stage == Stage::Umbrella && !model.report.posed) stage = Stage::Plain;
    if (!OnHead(stage) || (stand && (stand->report.problem || !stand->file))) stand = nullptr;
    if (!stand && (stage == Stage::StandA || stage == Stage::StandB)) stage = Stage::Plain; // 台が読めない時は、品だけを出す
    const auto more = stand ? std::uint32_t(stand->file.size) + stand->report.need + 256 : stage == Stage::Umbrella ? PoseExtra : 0;
    const auto bytes = (std::uint32_t(model.file.size) + model.report.need + more + HeapExtra + 127) & ~127u;
    if (reinterpret_cast<std::uint32_t (*)(void *, int)>(sead_ExpHeap_getMaxAllocatableSize_addr)(reinterpret_cast<void *>(parent), 128) < bytes + KeepFree) return Outcome::NoRoom;
    state = {};
    held = true;
    state.bounds = Measure(model.file.data.get(), model.file.size);
    state.stage = stage;
    static char name[] = "gohan ModelPreview";
    const std::array<Address, 2> safe_name{sead_SafeStringBase_char_vtable, reinterpret_cast<Address>(name)};
    reinterpret_cast<void (*)(void *)>(HeapAllocator_Ctor_addr)(state.allocator);
    if (reinterpret_cast<int (*)(void *, std::uint32_t, void *, const void *, int, std::uint32_t)>(Heap_CreateNamed_0_addr)(state.allocator, bytes, reinterpret_cast<void *>(parent), safe_name.data(), 1, 0) != 1 ||
        !memory::IsHeapPointer(state.allocator[1])) { Release(); return Outcome::NoRoom; }
    auto made = Make(state.item, model);
    if (made == Outcome::Ok && stand) made = Make(state.stand, *stand);
    if (made == Outcome::Ok && stage == Stage::Umbrella && !Pose()) made = Outcome::Failed;
    if (made != Outcome::Ok) { Release(); return made; }
    state.built = true;
    return Outcome::Ok;
}
void Drop() { if (held) state.dropping = true; }
void Step(bool visible, const Spin &spin) {
    if (!held) return;
    if (state.dropping) { if (++state.quiet > QuietFrames) Release(); return; }
    if (!visible || !state.built) return;
    const auto place = Place(state.bounds, state.stage, spin);
    if (state.stand.instance[1]) Submit(state.stand, place);
    Submit(state.item, OnHead(state.stage) ? Within(place, HeadBone(state.stage)) : place);
}
void Shutdown() {
    ready = false; // 持っている物は残す。終わる時は、ゲームの置き場ごと消える
}
#undef CALL
} // namespace gohan::game::model_preview
#endif
