#include "game/fgobj_tint.hpp"
#include "game/generated/api.hpp"
#include <cstring>

namespace gohan::game::fgobj_tint {
namespace {
using namespace generated;
using U = std::uint32_t;
// 描画の控え（symbols に型が無い大域変数。種類 0 の描き方が使う）: 形状の鍵・材質の番号・結んだ形状。
constexpr std::uintptr_t LastShapeKey = 0x00948E94, LastMaterialNo = 0x00948E98, BoundShape = 0x00948E9C;
// 物体（FgobjObject）・体・資源・メッシュの欄。
constexpr unsigned ObjX = 40, ObjY = 44, ObjPreDraw = 120, ObjBody = 264;
constexpr unsigned NodeRes = 8, NodeMaterials = 0x164, NodeMeshBegin = 0x170, NodeMeshEnd = 0x174;
constexpr unsigned ResMeshCount = 180, ResMeshes = 184, ResShapes = 200;
constexpr unsigned MeshShape = 24, MeshMaterial = 28, MeshPrimitive = 40, MeshTail = 104, MeshTailBytes = 108;
constexpr unsigned CtxInner = 8, InnerMaterial = 32;
using DrawFn = void (*)(U obj, U ctx, const float *view);
using PreDrawFn = void (*)(U obj, U ctx);

const std::uint8_t *map = nullptr;
Style styles[3]{};
const Style *current = nullptr; // 今描いている物体の色（段 5 を足す時に読む）
U chain = 0;                    // 包んでいる間だけ: 物体が元から持っていた描く直前の関数

U Word(U a) { U v; std::memcpy(&v, reinterpret_cast<const void *>(a), 4); return v; }
void Put(U a, U v) { std::memcpy(reinterpret_cast<void *>(a), &v, 4); }
U Rel(U a) { const U r = Word(a); return r ? a + r : 0; }

const Style *StyleOf(U obj) {
    if (!map) return nullptr;
    const auto x = std::int32_t(Word(obj + ObjX)), y = std::int32_t(Word(obj + ObjY));
    if (x < 0 || y < 0 || x >= TilesX || y >= TilesY) return nullptr;
    const auto k = map[y * TilesX + x];
    return k >= 1 && k <= 3 ? &styles[k - 1] : nullptr;
}
// 段 5 = 定数色と前段の出力を定数のアルファで混ぜる（RGB だけ。アルファは前段のまま）。ゲームのフェードと同じ組み立て・書き出し。
void EmitTint() {
    alignas(4) std::uint8_t st[24];
    reinterpret_cast<TevStage_Init_t>(TevStage_Init_addr)(st, 5);
    st[0] = 4;                             // RGB: interpolate
    st[1] = 0; st[2] = 0; st[3] = 2;       // 演算子: 色 / 色 / アルファ
    st[4] = 14; st[5] = 15; st[6] = 14;    // 入力: 定数 / 前段 / 定数
    st[18] = std::uint8_t(current->rgb); st[19] = std::uint8_t(current->rgb >> 8); st[20] = std::uint8_t(current->rgb >> 16);
    st[21] = current->strength;
    unsigned p = 0;
    reinterpret_cast<GpuCmd_GetProperty_t>(GpuCmd_GetProperty_addr)(520, &p);
    const auto end = reinterpret_cast<std::uintptr_t>(reinterpret_cast<TevStage_Emit_t>(TevStage_Emit_addr)(st, reinterpret_cast<int *>(p)));
    reinterpret_cast<GpuCmd_Advance_t>(GpuCmd_Advance_addr)(unsigned(end - p) & ~3u);
}
// 描いた後: 材質の番号・形状の控えと描画の控えを捨てる（ゲームのフェードの後と同じ）。
void ForgetDrawState() {
    Put(LastShapeKey, 0xFFFFFFFFu);
    Put(LastMaterialNo, 0xFFFFFFFFu);
    Put(BoundShape, 0);
    reinterpret_cast<gfx_ResetDrawStateCache_t>(gfx_ResetDrawStateCache_addr)(0x1FFF);
}
void TintPreDraw(U obj, U ctx) {
    if (chain) reinterpret_cast<PreDrawFn>(chain)(obj, ctx);
    EmitTint();
}
// 種類 0（材質の番号の控えつき）: 物体の「描く直前の関数」を一時的に自前に替えて元の関数で描く。
void DrawTinted0(U obj, U ctx, const float *view) {
    current = StyleOf(obj);
    if (!current) { reinterpret_cast<DrawFn>(fgobj_Object_DrawCached_addr)(obj, ctx, view); return; }
    const U old = Word(obj + ObjPreDraw);
    chain = old;
    Put(obj + ObjPreDraw, U(reinterpret_cast<std::uintptr_t>(&TintPreDraw)));
    reinterpret_cast<DrawFn>(fgobj_Object_DrawCached_addr)(obj, ctx, view);
    Put(obj + ObjPreDraw, old);
    chain = 0;
    ForgetDrawState();
}
// 1 メッシュ（ゲームのメッシュの描き方と同じ手順）。材質を結んだ直後に段 5 を足す。
void DrawMeshTinted(U ctx, U mesh, U node) {
    const U res = Word(node + NodeRes);
    const U shapes = Rel(res + ResShapes);
    const U shape = Rel(shapes + 4 * Word(mesh + MeshShape));
    const U inner = Word(ctx + CtxInner);
    Put(inner + InnerMaterial, Word(Word(node + NodeMaterials) + 4 * Word(mesh + MeshMaterial)));
    reinterpret_cast<void (*)(U, U)>(gfx_RenderContext_BindMaterial_addr)(inner, 0);
    EmitTint();
    reinterpret_cast<void (*)(U, U)>(gfx_BindShape_addr)(inner, mesh);
    reinterpret_cast<void (*)(U, U, U, U)>(gfx_DrawShapePrimitives_addr)(ctx, node, shape, Word(mesh + MeshPrimitive));
    // メッシュの尾のコマンドを写す。
    const U bytes = Word(mesh + MeshTailBytes), cursor = Word(g_GpuCmdPtr_addr);
    std::memcpy(reinterpret_cast<void *>(cursor), reinterpret_cast<const void *>(Word(mesh + MeshTail)), bytes);
    Put(g_GpuCmdPtr_addr, cursor + (bytes & ~3u));
}
// 種類 1（控えを捨ててからメッシュごと）: 同じ手順を自前で。
void DrawTinted1(U obj, U ctx, const float *view) {
    current = StyleOf(obj);
    if (!current) { reinterpret_cast<DrawFn>(fgobj_Object_DrawFull_addr)(obj, ctx, view); return; }
    const U node = Word(obj + ObjBody);
    reinterpret_cast<void (*)(U, const float *)>(fgobj_Object_SetModelView_addr)(obj, view);
    ForgetDrawState();
    U it = Word(node + NodeMeshBegin), end = Word(node + NodeMeshEnd);
    if (it == end) {
        const U res = Word(node + NodeRes);
        it = Rel(res + ResMeshes);
        end = it + 4 * Word(res + ResMeshCount);
    }
    for (; it != end; it += 4) if (Word(it)) DrawMeshTinted(ctx, it + Word(it), node);
    ForgetDrawState();
}
Entry (&Table())[2] { return *reinterpret_cast<Entry (*)[2]>(kFgobjDrawFuncTable_addr); }
std::uintptr_t Wrap0() { return reinterpret_cast<std::uintptr_t>(&DrawTinted0); }
std::uintptr_t Wrap1() { return reinterpret_cast<std::uintptr_t>(&DrawTinted1); }
}

bool Set(const std::uint8_t *kinds, const Style (&s)[3]) {
    for (unsigned i = 0; i < 3; ++i) styles[i] = s[i];
    if (!kinds) { map = nullptr; return true; }
    if (!InstallTable(Table(), fgobj_Object_DrawCached_addr, fgobj_Object_DrawFull_addr, Wrap0(), Wrap1())) { map = nullptr; return false; }
    map = kinds;
    return true;
}
void Clear() {
    map = nullptr;
    RemoveTable(Table(), fgobj_Object_DrawCached_addr, fgobj_Object_DrawFull_addr, Wrap0(), Wrap1());
}
} // namespace gohan::game::fgobj_tint
