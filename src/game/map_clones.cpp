#include "game/map_clones.hpp"
#include "game/generated/api.hpp"
#include "game/material_tint.hpp"
#include "game/memory.hpp"
#include "game/scene_native.hpp"
#include <3ds.h>
#include <array>
#include <cstring>
#include <new>

// 作りの要点（旧版の実機で落ちた点を含む）:
// - 村の物体の材質は書き換えない。物体の材質は同じモデルの物体で共有されている。体は物体の資源から自前のヒープに作る。
// - 共有の TEV は自前のヒープへ写し、体ごとの色の部分の未使用の欄（+648）から指す。写しの参照表は、元の表が解ける時だけ
//   元を指し、解けなければ全部 0 の表を指す（解けない表を書き出しが辿って落ちた）。
// - 体を壊す前に、色の部分の +648 を外して自前の TEV を返す（外さずに壊すと、ゲームの後片付けが元のモデルの参照を外し、
//   そのモデルを描いた所で落ちた）。
// - 全部の材質を用意できた体だけ、書き出しを汎用へ替える（簡易の書き出しのままだと色が届かない）。
namespace gohan::game::map_clones {
namespace {
using namespace generated;
using U = std::uint32_t;
using A = std::uintptr_t;
using Matrix = std::array<float, 12>;
template<class F> F *Call(A address) { return reinterpret_cast<F *>(address); }
bool Read(A a, std::size_t n = 4) { return a && memory::Readable(a, n); }
U Word(A a) { U x = 0; if (Read(a)) std::memcpy(&x, reinterpret_cast<void *>(a), 4); return x; }
std::uint8_t Byte(A a) { return Read(a, 1) ? *reinterpret_cast<const std::uint8_t *>(a) : 0; }
void Put(A a, U v) { if (Read(a)) std::memcpy(reinterpret_cast<void *>(a), &v, 4); }
bool Heap(A a) { return memory::IsHeapPointer(a) && (a & 3) == 0 && Read(a); }
template<class T> A At(T *p) { return reinterpret_cast<A>(p); }
U Contiguous(A heap) {
    return Heap(heap) ? Call<U(void *, int)>(sead_ExpHeap_getMaxAllocatableSize_addr)(reinterpret_cast<void *>(heap), 4) : 0;
}

// ---- ゲーム側の欄 ----
constexpr A OutdoorFlag = 0x00948E5F;           // s8: 屋外
constexpr U ProcFgResource = 0x34, ProcItemResource = 0x13C, ProcFgTable = 0x414;
constexpr U ProcObjects = 13732, ObjNext = 8, ObjX = 40, ObjY = 44, ObjNode = 92; // 物体の連結（ノード = ホルダの +4）
constexpr unsigned MaxWalk = 4096;
constexpr U NodeRes = 8, NodeMaterials = 0x164, NodeMeshBegin = 0x170, NodeMeshEnd = 0x174;
constexpr U NodeVisBegin = 0x17C, NodeVisEnd = 0x180, NodeActivator = 0x1EC;
constexpr U ResMeshCount = 180, ResMeshes = 184, ResVisDict = 208, ResLayer = 32;
constexpr U MeshMaterial = 28, MeshVisible = 36, MeshVisIndex = 38;
constexpr U MatResource = 8, MatColour = 48, MatTev = 72, MatFrag = 80, MatLighting = 0x44;
constexpr U ResTevRel = 648, ResTevKey = 712, FragKey = 720, ResColours = 36;
constexpr U TevLutRel = 40;
constexpr U FragFbRead = 300, FragCheckA = 320, FragCheckB = 324, FragBlend = 328, FragBlendColour = 336;
constexpr U BlendConstAlpha = (12u << 16) | (13u << 20) | (1u << 24) | (13u << 28);
constexpr U RefDirect = 0x80000000u, RefRelative = 0x40000000u;
constexpr unsigned MaxMaterials = 16;
// ---- 見た目 ----
constexpr U White = 0x00FFFFFFu;
constexpr std::uint8_t WhiteTint = 0x60, Alpha = 0xA0;
constexpr float Lift = 6.0f;                     // 世界の長さ（1 マス = 32）
// ---- ヒープと体 ----
constexpr U HeapBig = 0x40000, HeapSmall = 0x20000, ParentReserve = 0x10000, HeapLow = 0x1000;
constexpr U BodyRoom = 0x3000, DrawerRoom = 2048, CommandRoom = 0x1000;
constexpr unsigned MaxSlots = 32, CreatesPerFrame = 3, QuietFrames = 4, MaxLayerUndo = 64, MaxShared = 64, MaxFragUndo = 3 * MaxShared;
constexpr std::uint8_t NoSlot = 0xFF;

struct Slot {
    alignas(32) std::array<U, 4> holder{};
    A res = 0;
    unsigned idle = 0;
    bool made = false, live = false, broken = false, tinted = false, used = false;
};
struct Want { A res; std::int16_t x, y; std::uint8_t slot; };
struct Batch { U *holder; const Matrix *matrices; unsigned count; };
struct LayerUndo { A res; U old; };
struct State {
    alignas(32) std::array<U, 4> alloc{}, drawer{};
    std::array<A, 2> name{};
    A proc = 0, res = 0; // 作った時の場面
    std::array<Slot, MaxSlots> slots{};
    std::array<LayerUndo, MaxLayerUndo> layers{};
    unsigned layer_count = 0;
    // 体ごとでないフラグメントの部分に書いた語の元の値（片付けで戻す）。
    std::array<LayerUndo, MaxFragUndo> frags{};
    std::array<A, MaxShared> shared{};
    unsigned frag_count = 0, shared_count = 0;
    // 体を作れなかった資源（片付けまで試さない。毎フレーム作り直して枠とヒープを使い切らない）。
    std::array<A, MaxSlots> failed{};
    unsigned failed_count = 0;
    std::array<Want, MaxClones> wants{};
    unsigned want_count = 0;
    std::array<Matrix, MaxClones> matrices{}; // 描画ノードがこのフレームの描画で読む
    std::array<Batch, MaxSlots> batches{};
    unsigned batch_count = 0, quiet = 0;
    bool heap = false;
};
State *state = nullptr;
const char HeapName[] = "gohan MapClones";

void *Alloc(State &s, U size) {
    if (!s.heap) return nullptr;
    auto **vt = *reinterpret_cast<void ***>(s.alloc.data());
    return reinterpret_cast<void *(*)(void *, U, int)>(vt[2])(s.alloc.data(), size, 4);
}
void FreeOwn(State &s, A p) {
    if (!s.heap || !p) return;
    auto **vt = *reinterpret_cast<void ***>(s.alloc.data());
    reinterpret_cast<void (*)(void *, void *)>(vt[3])(s.alloc.data(), reinterpret_cast<void *>(p));
}
bool HeapRoom(State &s, U need) { return s.heap && Contiguous(s.alloc[1]) >= need + HeapLow; }

// ---- 描く（層ごと。材質の層と同じ層の時だけ描く）----
bool MeshShown(A node, A mesh) {
    const bool on = Byte(mesh + MeshVisible) != 0;
    std::int16_t vi = -1;
    if (Read(mesh + MeshVisIndex, 2)) std::memcpy(&vi, reinterpret_cast<void *>(mesh + MeshVisIndex), 2);
    if (vi < 0) return on;
    A entry = 0;
    const A begin = Word(node + NodeVisBegin), end = Word(node + NodeVisEnd);
    if (begin == end) {
        const A dict_rel = Word(node + NodeRes) + ResVisDict, dict = Word(dict_rel) ? dict_rel + Word(dict_rel) : 0;
        const A slot = dict ? dict + 16 * U(vi) + 40 : 0;
        entry = slot && Word(slot) ? slot + Word(slot) : 0;
    } else if (end >= begin && U(vi) < (end - begin) / 8) entry = begin + 8 * U(vi);
    return entry && Byte(entry + 4) != 0 && on;
}
void DrawMeshes(A ctx, A node, U layer) {
    A it = Word(node + NodeMeshBegin), end = Word(node + NodeMeshEnd);
    if (it == end) {
        const A res = Word(node + NodeRes), rel = res + ResMeshes;
        it = Word(rel) ? rel + Word(rel) : 0;
        end = it + 4 * Word(res + ResMeshCount);
    }
    if (!it || end < it || (end - it) % 4 || (end - it) / 4 > 1024 || !Read(it, end - it)) return;
    const A materials = Word(node + NodeMaterials);
    for (; it != end; it += 4) {
        const A mesh = Word(it) ? it + Word(it) : 0;
        if (!Read(mesh, 40) || !MeshShown(node, mesh)) continue;
        const A material = Word(materials + 4 * Word(mesh + MeshMaterial));
        if ((Word(Word(material + MatResource) + ResLayer) & 0xFFu) != layer) continue;
        Call<void(A, A, A)>(gfx_DrawMesh_addr)(ctx, mesh, node);
    }
}
// 体ごとに置き場の行列を変えて描く。1 か所ごとに「最後に行列を送った体」を忘れさせる（同じ体を続けて描くと
// 行列を送り直さず、全部 1 か所目に重なる）。体の視点の行列は、村の物体と同じく偽の物体を渡して作る。
void DrawBatches(A ctx, A user, U layer) {
    auto *s = reinterpret_cast<State *>(user);
    if (!s || s != state || !s->batch_count || !Read(ctx, 12)) return;
    const A inner = Word(ctx + 8);
    if (!Read(inner + 28) || !Read(g_FgobjRenderCamera_addr + 164, 48)) return;
    alignas(8) std::array<U, 68> fake{};
    for (unsigned b = 0; b < s->batch_count; ++b) {
        const auto &batch = s->batches[b];
        const A node = batch.holder[1];
        if (!Heap(node)) continue;
        fake[66] = U(node); fake[67] = 0; // +264 = 体、+268 = アニメ無し
        for (unsigned i = 0; i < batch.count; ++i) {
            if (Word(g_GpuCmdEnd_addr) - Word(g_GpuCmdPtr_addr) < CommandRoom) break;
            Call<void(void *, const float *)>(TransformNodeHolder_SetMatrix3x4_addr)(batch.holder, batch.matrices[i].data());
            Call<void(void *)>(TransformNodeHolder_UpdateWorldAndSkeleton_addr)(batch.holder);
            Call<void(const void *, const float *)>(fgobj_Object_SetModelView_addr)(
                fake.data(), reinterpret_cast<const float *>(g_FgobjRenderCamera_addr + 164));
            Put(inner + 28, 0);
            DrawMeshes(ctx, node, layer);
        }
    }
    Put(inner + 28, 0);
}
void DrawLayer0(A ctx, A user) { DrawBatches(ctx, user, 0); }
void DrawLayer1(A ctx, A user) { DrawBatches(ctx, user, 1); }

bool EnsureHeap(State &s) {
    if (s.heap) return true;
    const A parent = Word(g_ParentHeap_addr), proc = Word(g_FgobjProc_addr);
    if (!Heap(parent) || Word(parent) != vtbl_sead_ExpHeap_addr || !Heap(proc)) return false;
    // 親ヒープに作る塊は連続した空きから取るので、連続した空きで決める（親に 64 KB 残す）。
    const U room = Contiguous(parent);
    U bytes = HeapBig;
    if (room < bytes + ParentReserve) bytes = HeapSmall;
    if (room < bytes + ParentReserve) return false;
    s.name = {sead_SafeStringBase_char_vtable, At(HeapName)};
    Call<void(void *)>(HeapAllocator_Ctor_addr)(s.alloc.data());
    using CreateHeap = int(void *, U, void *, const void *, int, U);
    if (Call<CreateHeap>(Heap_CreateNamed_0_addr)(s.alloc.data(), bytes, reinterpret_cast<void *>(parent), s.name.data(), 1, 0) != 1 ||
        !Heap(s.alloc[1])) {
        s.alloc = {};
        return false;
    }
    s.heap = true;
    s.proc = proc;
    s.res = Word(proc + ProcFgResource);
    // 描画ノード。作る関数は確保の失敗を確かめないので、空きを見てから。作れなければヒープも返す。
    if (HeapRoom(s, DrawerRoom)) Call<void(void *, void *)>(g3d_FuncNode_Create_addr)(s.drawer.data(), s.alloc.data());
    if (!Heap(s.drawer[1])) {
        Call<void(void *)>(HeapAllocator_DestroyHeap_addr)(s.alloc.data());
        s.alloc = {}; s.drawer = {}; s.heap = false;
        return false;
    }
    Call<void(void *, void (*)(A, A), void (*)(A, A), A)>(g3d_FuncNode_SetCallbacks_addr)(s.drawer.data(), DrawLayer0, DrawLayer1, At(&s));
    return true;
}

// ---- 書き出し関数（自前の体だけ汎用へ）。写しの仮想表は元の表ごとに 1 つ、返さない ----
struct VtCopy { U orig; U words[6]; };
constexpr unsigned MaxVt = 8;
VtCopy vt_copies[MaxVt];
unsigned vt_count = 0;
bool SwapToGeneric(A node) {
    const A act = Word(node + NodeActivator);
    if (!Read(act)) return false;
    const A vt = Word(act);
    if (vt < 0x00100000u || vt >= 0x01000000u || !Read(vt - 4, 24)) return false;
    if (Word(vt + 12) == gfx_MaterialActivator_Activate_addr) return true;
    if (Word(vt + 12) != nwgfx_SimpleMaterialActivator_Activate_addr) return false;
    A copy = 0;
    for (unsigned i = 0; i < vt_count && !copy; ++i) if (vt_copies[i].orig == vt) copy = At(&vt_copies[i].words[1]);
    if (!copy) {
        if (vt_count >= MaxVt) return false;
        auto &c = vt_copies[vt_count++];
        c.orig = U(vt);
        for (unsigned j = 0; j < 6; ++j) c.words[j] = Word(vt - 4 + 4 * j);
        c.words[4] = U(gfx_MaterialActivator_Activate_addr); // 3 番目の関数（words[0] は型の情報）
        copy = At(&c.words[1]);
    }
    Put(act, U(copy));
    return true;
}

// ---- 参照表（フラグメントのライティングの表）の確認 ----
// 書き出しは表の 6 項目を相対で辿り、項目 +8 の相対の先を解く。型が 0x80000000 / 0x40000000（先が 0 でない）以外、
// または +8 が 0 だと NULL を読んで落ちる。項目が 0 なら飛ばすので、解けない表の代わりに全部 0 の表を指す。
alignas(8) U zero_lut[8];
bool LutSafe(A tev) {
    const U rel = Word(tev + TevLutRel);
    if (!rel) return false;
    const A table = tev + TevLutRel + rel;
    if (!Read(table, 24)) return false;
    for (unsigned i = 0; i < 6; ++i) {
        const U r = Word(table + 4 * i);
        if (!r) continue;
        const A entry = table + 4 * i + r;
        if (!Read(entry, 12)) return false;
        const U r2 = Word(entry + 8);
        if (!r2) return false;
        const A ref = entry + 8 + r2;
        if (!Read(ref, 16)) return false;
        const U type = Word(ref);
        if (type == RefDirect) continue;
        if (type != RefRelative || !Word(ref + 12) || !Read(ref + 12 + Word(ref + 12), 12)) return false;
    }
    return true;
}
void LinkLut(A copy, A source) {
    const A target = LutSafe(source) ? source + TevLutRel + Word(source + TevLutRel) : At(zero_lut);
    Put(copy + TevLutRel, U(target - (copy + TevLutRel)));
}

// ---- 層 1 への書き換え（村の物体と共有の資源に書くので、片付けで戻す）----
void SetLayer(State &s, A res) {
    if (!Read(res + ResLayer)) return;
    for (unsigned i = 0; i < s.layer_count; ++i) if (s.layers[i].res == res) return;
    if (s.layer_count >= MaxLayerUndo) return;
    s.layers[s.layer_count++] = {res, Word(res + ResLayer)};
    Put(res + ResLayer, (Word(res + ResLayer) & ~0xFFu) | 1u);
}
void RestoreLayers(State &s, bool write) {
    if (write) for (unsigned i = s.layer_count; i-- > 0;) Put(s.layers[i].res + ResLayer, s.layers[i].old);
    s.layer_count = 0;
    if (write) {
        for (unsigned i = s.frag_count; i-- > 0;) Put(s.frags[i].res, s.frags[i].old);
        // 鍵は元へ戻さず 0 にする（前回の書き出しと同じ鍵のままだと、ゲームが戻した設定を書き出さない）。
        for (unsigned i = 0; i < s.shared_count; ++i) Put(s.shared[i] + FragKey, 0);
    }
    s.frag_count = s.shared_count = 0;
}
// 体ごとでないフラグメントの部分 frag の 3 語を書き換える（元の値を覚える。同じ部分は 1 回だけ）。
bool RewriteShared(State &s, A frag) {
    for (unsigned i = 0; i < s.shared_count; ++i) if (s.shared[i] == frag) return true; // 書き換え済み
    if (s.shared_count >= MaxShared || s.frag_count + 3 > MaxFragUndo) return false;
    s.shared[s.shared_count++] = frag;
    const std::pair<U, U> writes[3] = {{FragFbRead, 0}, {FragBlend, BlendConstAlpha}, {FragBlendColour, U(Alpha) << 24}};
    for (const auto &w : writes) {
        s.frags[s.frag_count++] = {frag + w.first, Word(frag + w.first)};
        Put(frag + w.first, w.second);
    }
    Put(frag + FragKey, 0);
    return true;
}

bool Blends(const State &s, A frag) {
    U blend = Word(frag + FragBlend);
    // 共有のフラグメントを自分で書き換えた後は、元の値で判定する（自分の定数アルファを半透明と見ない）。
    for (unsigned i = 0; i < s.frag_count; ++i) if (s.frags[i].res == frag + FragBlend) blend = s.frags[i].old;
    return !(((blend >> 16) & 15) == 1 && ((blend >> 20) & 15) == 0);
}
// 材質 1 つ: 体ごとの色の部分に TEV の写しを結び、白を混ぜて半透明にする。false なら汎用へ替えない。
bool PrepareMaterial(State &s, A m) {
    const A res = Word(m + MatResource), colour = Word(m + MatColour), tevres = Word(m + MatTev);
    const A frag = Word(m + MatFrag), light = Word(m + MatLighting);
    if (!Read(res, FragKey + 4) || !Read(colour, FragKey + 4) || !Read(tevres, ResTevKey + 4) || !Read(frag, FragKey + 4) ||
        !Read(light, ResTevKey + 4)) return false;
    if (colour == res) return false;                  // 色の部分が体ごとでない（資源を書き換えることになる）
    if (light != res && light != colour) return false; // 知らない形
    if (colour == tevres) return false;               // ゲームが写した TEV（後片付けがその表を返すので触らない）
    const U src_rel = Word(tevres + ResTevRel);
    if (Word(colour + ResTevRel) || !src_rel || !HeapRoom(s, sizeof(material::Tev))) return false;
    const A src = tevres + ResTevRel + src_rel;
    if (!Read(src, sizeof(material::Tev))) return false;
    const A buf = At(Alloc(s, sizeof(material::Tev)));
    if (!buf) return false;
    std::memcpy(reinterpret_cast<void *>(buf), reinterpret_cast<const void *>(src), sizeof(material::Tev));
    LinkLut(buf, src);
    Put(colour + ResTevRel, U(buf - (colour + ResTevRel)));
    Put(m + MatTev, U(colour));
    Put(m + MatLighting, U(colour)); // 参照表も色の部分の +648 の先（安全な表）から読ませる
    auto &tev = *reinterpret_cast<material::Tev *>(buf);
    const bool blended = Blends(s, frag);
    const auto plan = material::Prepare(tev, std::span<const U, 55>(reinterpret_cast<const U *>(colour + ResColours), 55));
    const material::Colour white{White, WhiteTint};
    U c5;
    if (blended && plan != material::Plan::Replace) { // もとから半透明: TEV でアルファに掛ける
        material::ScaleAlpha(tev, true);
        c5 = (U(Alpha) << 24) | (material::Constant(white, true) & 0x00FFFFFFu);
    } else {
        c5 = material::Constant(white, plan == material::Plan::Replace);
    }
    Put(colour + ResColours + 4 * 54, c5);
    if (!blended && Word(frag + FragCheckA) == 0x00E40100u && Word(frag + FragCheckB) == 0x803F0100u) {
        // 旧版との差: フラグメントの部分が体ごとでなければ（同じモデルの村の物体と共有）、書いた語を覚えて片付けで戻す
        // （旧版は戻さず、村の物体が半透明のまま残るおそれがあった）。覚えきれなければ書かない。
        bool written = true;
        if (frag == colour) {
            Put(frag + FragFbRead, 0);
            Put(frag + FragBlend, BlendConstAlpha);
            Put(frag + FragBlendColour, U(Alpha) << 24);
        } else {
            written = RewriteShared(s, frag);
        }
        if (written) {
            Put(colour + FragKey, 0);
            SetLayer(s, res); // 層 1 = 不透明の後
        }
    }
    return true;
}
bool PrepareNode(State &s, A node) {
    const A array = Word(node + NodeMaterials);
    if (!Read(array, 4 * MaxMaterials)) return false;
    unsigned count = 0;
    for (unsigned k = 0; k < MaxMaterials; ++k) {
        const A m = Word(array + 4 * k);
        if (!memory::IsClass(m, "N2nw3gfx8MaterialE") || !Read(m, MatFrag + 4)) break;
        if (!PrepareMaterial(s, m)) return false;
        ++count;
    }
    return count && SwapToGeneric(node);
}
bool BuildSlot(State &s, Slot &slot, A res) {
    if (!EnsureHeap(s) || !HeapRoom(s, BodyRoom)) return false;
    slot.holder = {};
    Call<void(void *)>(g3d_SkeletalModel_Ctor_addr)(slot.holder.data());
    slot.made = true; slot.res = res; slot.tinted = false;
    const int created = Call<int(void *, void *, void *, void *, U, U, U)>(ModelInstance_Create_addr)(
        slot.holder.data(), reinterpret_cast<void *>(res), s.alloc.data(), s.alloc.data(), 0x834, 1, 3);
    const A node = slot.holder[1];
    if (created != 1 || !Heap(node) || !Heap(Word(node + NodeActivator))) {
        slot.broken = Heap(node); // 途中まで作った体は壊さない（ヒープごと返す）
        return false;
    }
    if (Word(node + NodeMeshBegin) == Word(node + NodeMeshEnd)) { slot.broken = true; return false; } // 壊すと資源へ書く形
    slot.live = true;
    slot.tinted = PrepareNode(s, node);
    return true;
}
// 色の部分の +648 に結んだ自前の TEV を外して返す（壊す前に必ず）。
void DetachOwnTev(State &s, A node) {
    const A array = Word(node + NodeMaterials);
    if (!Read(array, 4 * MaxMaterials)) return;
    for (unsigned k = 0; k < MaxMaterials; ++k) {
        const A m = Word(array + 4 * k);
        if (!memory::IsClass(m, "N2nw3gfx8MaterialE") || !Read(m, MatFrag + 4)) break;
        const A colour = Word(m + MatColour);
        if (colour == Word(m + MatResource) || !Read(colour + ResTevRel)) continue;
        const U rel = Word(colour + ResTevRel);
        if (!rel) continue;
        Put(colour + ResTevRel, 0);
        FreeOwn(s, colour + ResTevRel + rel);
    }
}
void DestroySlot(State &s, Slot &slot) {
    if (slot.live && slot.holder[1]) {
        DetachOwnTev(s, slot.holder[1]);
        Call<void(void *)>(ModelInstance_Destroy_addr)(slot.holder.data());
    }
    slot = Slot{};
}

// ---- モデルの引き方（村の物体を作る時のゲームの引き方と同じ。元のマスに物体が無い時だけ使う）----
A ResolveModel(U value, int x, int y) {
    const A proc = Word(g_FgobjProc_addr);
    const auto outdoor = std::int8_t(Byte(OutdoorFlag));
    if (!Heap(proc) || !outdoor) return 0;
    U item = value;
    const auto *ip = reinterpret_cast<const ItemID *>(&item);
    const std::uint16_t id = std::uint16_t(item & 0x7FFFu);
    const char *name = nullptr;
    A set = proc + ProcFgResource;
    auto sand = [&] { return Call<int(int, int, int)>(Field_GetCollisionClassAtCellXZ_addr)(x, y, 0) == 1; };
    if (item >> 31) { // 埋まっている
        name = id == 8352 ? (sand() ? "fg_crack_sand_s" : "fg_crack_soil_s") : (sand() ? "fg_crack_sand" : "fg_crack_soil");
    } else if (id == 158) {
        name = sand() ? "fg_hole_sand" : "fg_hole_soil";
    } else if (id > 0xFD) {
        if (Call<BOOL(const ItemID *)>(Item_IsInParamRange_addr)(ip)) {
            const A rec = At(Call<const ItemParamRecord *(const ItemID *)>(ItemParam_GetRecord_addr)(ip));
            if (!Read(rec, 12)) return 0;
            std::uint8_t type = Byte(rec + 11);
            if (type >= 0xAA) type = 0;
            if (Call<BOOL(const ItemID *)>(FurnitureItem_HasVariantFlags_addr)(ip))
                type = Call<BOOL(const ItemID *)>(FurnitureItem_IsVariantClass8_addr)(ip) ? 9 : 8;
            name = Call<const char *(std::uint8_t *, int)>(ItemModel_NameForType_addr)(&type, outdoor);
            set = proc + ProcItemResource;
        } else if (Call<BOOL(const ItemID *)>(Item_IsWrapped_addr)(ip)) {
            name = "fg_wrapping_out"; // 屋外だけで使う
            set = proc + ProcItemResource;
        } else {
            return 0;
        }
    } else { // 村の物体: 形の表の名前
        const A def = A(U(Call<int(std::uint16_t *)>(Item_GetFieldObjDef_addr)(reinterpret_cast<std::uint16_t *>(&item))));
        if (!Read(def, 16)) return 0;
        U n = Byte(def + 12);
        if (n >= 0x87) n = 0;
        const A table = Word(proc + ProcFgTable);
        if (!Read(table + 22 * n, 22)) return 0;
        name = reinterpret_cast<const char *>(table + 22 * n + 5);
    }
    if (!name || !Read(At(name), 1)) return 0;
    const A model = At(Call<void *(void *, const char *)>(G3dResource_FindModelByName_addr)(reinterpret_cast<void *>(set), name));
    return Heap(model) ? model : 0;
}

void MatrixAtTile(int x, int y, Matrix &m) {
    std::array<float, 3> p{float(32 * x + 16), 0.0f, float(32 * y + 16)};
    p[1] = Call<float(const float *, U)>(Field_GetGroundHeightAtWorld_addr)(p.data(), 0) + Lift;
    scene::Native::PositionMatrix(p, m);
}

void StepSlots(State &s) {
    for (auto &slot : s.slots) slot.used = false;
    // 1. 要求ごとに体を決める（同じ資源なら同じ体。無ければ作る。1 フレームに 3 つまで）。
    unsigned creates = 0;
    for (unsigned c = 0; c < s.want_count; ++c) {
        auto &w = s.wants[c];
        w.slot = NoSlot;
        Slot *slot = nullptr;
        for (auto &t : s.slots) if (!slot && t.live && t.res == w.res) slot = &t;
        if (!slot) {
            bool failed = false;
            for (unsigned i = 0; i < s.failed_count && !failed; ++i) failed = s.failed[i] == w.res;
            if (failed || creates >= CreatesPerFrame) continue;
            // 空きの枠（作りかけで壊せない枠は使わない。作れずに何も残っていない枠は使い回す）。
            for (auto &t : s.slots) if (!slot && (!t.made || (!t.live && !t.broken))) slot = &t;
            for (auto &t : s.slots) // 空きが無ければ、しばらく描いていない体を作り直す
                if (!slot && t.live && !t.used && t.idle >= QuietFrames) { DestroySlot(s, t); slot = &t; }
            if (!slot) continue;
            ++creates;
            if (!BuildSlot(s, *slot, w.res)) {
                // 旧版との差: 作れなかった資源は片付けまで試さない（旧版は毎フレーム作り直して 32 の枠を使い切った）。
                if (s.heap && s.failed_count < MaxSlots) s.failed[s.failed_count++] = w.res;
                continue;
            }
        }
        slot->used = true;
        slot->idle = 0;
        w.slot = std::uint8_t(slot - s.slots.data());
    }
    // 2. 体ごとに置き場の行列を続けて並べ、束にして描画ノードへ渡す。
    unsigned n = 0;
    s.batch_count = 0;
    for (unsigned i = 0; i < MaxSlots; ++i) {
        if (!s.slots[i].used) continue;
        const unsigned start = n;
        for (unsigned c = 0; c < s.want_count && n < MaxClones; ++c)
            if (s.wants[c].slot == i) MatrixAtTile(s.wants[c].x, s.wants[c].y, s.matrices[n++]);
        if (n != start) s.batches[s.batch_count++] = {s.slots[i].holder.data(), &s.matrices[start], n - start};
    }
    // 0 = 通常の描画。毎フレーム出し直さないと描かれない。
    if (s.batch_count && Heap(s.drawer[1])) Call<void(void *, int)>(Scene_SubmitNode_addr)(s.drawer.data(), 0);
    for (auto &slot : s.slots) if (!slot.used && slot.idle < 0xFFFFu) ++slot.idle;
}

bool SceneSame(const State &s) {
    const A proc = Word(g_FgobjProc_addr);
    return Heap(proc) && proc == s.proc && Word(proc + ProcFgResource) == s.res && std::int8_t(Byte(OutdoorFlag)) != 0;
}
// 場面が同じなら 描画ノード → 体 → 層 → ヒープ の順に返す。変わっていたら（屋外を離れた時を含む）描画ノード・体・
// 共有の資源には触らず、ヒープだけ返す（物体の持ち主と資源の番地が使い回されていても書かない。旧版と同じ）。
void TearDown(bool same) {
    if (!state) return;
    auto &s = *state;
    if (same && s.heap) {
        if (s.drawer[1]) Call<void(void *)>(SceneNodeHolder_Destroy_addr)(s.drawer.data()); // 描画ノードが先（体を読む）
        for (auto &slot : s.slots) if (slot.made && !slot.broken) DestroySlot(s, slot);
        RestoreLayers(s, true);
    }
    if (s.heap && s.alloc[1]) Call<void(void *)>(HeapAllocator_DestroyHeap_addr)(s.alloc.data());
    delete state;
    state = nullptr;
}
} // namespace

void Frame(std::span<const Clone> clones) {
    if (state && state->heap && !SceneSame(*state)) { TearDown(false); return; }
    if (!state) {
        if (clones.empty()) return;
        state = new (std::nothrow) State;
        if (!state) return;
    }
    auto &s = *state;
    s.want_count = 0;
    const A proc = Word(g_FgobjProc_addr);
    if (!clones.empty() && Heap(proc) && std::int8_t(Byte(OutdoorFlag)) != 0) {
        // 物体を辿って、元のマスの物体の資源を拾う（物体には書かない）。
        std::array<A, MaxClones> sources{};
        const unsigned count = clones.size() < MaxClones ? unsigned(clones.size()) : MaxClones;
        A obj = Word(proc + ProcObjects);
        for (unsigned k = 0; obj && k < MaxWalk; ++k) {
            if (!Read(obj, ObjNode + 4)) break;
            const A next = Word(obj + ObjNext);
            const int x = int(Word(obj + ObjX)), y = int(Word(obj + ObjY));
            const A node = Word(obj + ObjNode);
            if (x >= 0 && y >= 0 && x < 112 && y < 96 && Read(node, NodeRes + 4)) {
                const A res = Word(node + NodeRes);
                if (Heap(res))
                    for (unsigned c = 0; c < count; ++c)
                        if (!sources[c] && clones[c].src_x == x && clones[c].src_y == y) sources[c] = res;
            }
            obj = next;
        }
        for (unsigned c = 0; c < count; ++c) {
            const A res = sources[c] ? sources[c] : ResolveModel(clones[c].item, clones[c].x, clones[c].y);
            if (res) s.wants[s.want_count++] = {res, std::int16_t(clones[c].x), std::int16_t(clones[c].y), NoSlot};
        }
    }
    StepSlots(s);
    // 何も描かなくなったら、しばらく待って返す。
    if (s.want_count) s.quiet = 0;
    else if (++s.quiet >= QuietFrames) TearDown(s.heap);
}
bool Active() { return state != nullptr; }
void Abandon() {
    if (!state) return;
    const bool same = state->heap && SceneSame(*state);
    if (same) svcSleepThread(2 * 16666667LL); // 出した描画ノードを描き終えるまで
    TearDown(same);
}
} // namespace gohan::game::map_clones
