#include "game/building_highlight.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

namespace gohan::game::highlight {
namespace {
using namespace generated;
using Addr = std::uintptr_t;

constexpr std::uint32_t StrcLists[] = {0x6758, 0x6774, 0x67A8, 0x67CC, 0x68A0, 0x68B0, 0x68C0, 0x6A5C};
constexpr std::uint32_t ActorBuildingId = 0x66, ActorPosition = 0x14, ActorDestroying = 0x0F, ProcessSlotId = 0x04;
constexpr std::uint32_t NodeStride = 20, NodeParent = 4, NodeFirstChild = 8, NodeNextSibling = 16;
constexpr std::uint32_t ModelMaterials = 0x164, ModelActivator = 0x1EC;
constexpr std::uint32_t MatColour = 48, MatTev = 72, MatFrag = 80, MatResource = 8;
constexpr std::uint32_t ResTevRel = 648, ResTevKey = 712, ResFragKey = 720, ResColours = 36;
constexpr std::uint32_t ResConst5 = ResColours + 4 * 54, ResLayer = 32, TranslucentLayer = 1;
constexpr std::uint32_t TevBytes = 244, TevStage0 = 44, TevStageBytes = 28, TevUpdateWord = 228, TevLutRel = 40;
constexpr std::uint32_t FragFbRead = 300, FragCheckA = 320, FragCheckB = 324, FragBlend = 328, FragBlendColour = 336;
// 定数アルファ／1-定数アルファ（色）、1／1-定数アルファ（アルファ）。
constexpr std::uint32_t BlendConstAlpha = (12u << 16) | (13u << 20) | (1u << 24) | (13u << 28);
constexpr char Model[] = "N2nw3gfx5ModelE", SkeletalModel[] = "N2nw3gfx13SkeletalModelE", Material[] = "N2nw3gfx8MaterialE";
constexpr char HobjPrefix[] = "N4hobj", Flag[] = "6BsFlag", Office[] = "12AcStrcOffice", TicketMachine[] = "19AcHomeTicketMachine";
constexpr unsigned MaxProcs = 16, MaxModels = 24, MaxMaterials = 64, MaxActivators = 24, MaxUndo = 512, UndoBytes = 24 * 1024;
constexpr unsigned RetryFrames = 90; // 建てた直後は実体ができるまで（30 fps で 3 秒）4 フレームごとにやり直す

struct Undo { Addr addr; std::uint16_t len, off; };
// alpha_in_const: もとからブレンドしている材質。不透明度は定数色 5 のアルファ（TEV で元のアルファに掛ける）。
struct Animated { Addr const5; Addr blend_colour; bool premultiplied, alpha_in_const; };
// 光らせている間だけ持つ領域（約 43 KB）。GPU はこれを直接読まない（TEV の写しは色の部分から相対で指す）。
struct Storage {
    alignas(4) std::uint8_t tev[MaxMaterials][TevBytes];
    alignas(4) std::uint32_t vtables[MaxActivators][6];
    Undo undo[MaxUndo];
    alignas(4) std::uint8_t undo_data[UndoBytes];
    Animated anim[MaxMaterials];
    unsigned undo_count = 0, undo_used = 0, tev_used = 0, vt_used = 0, anim_count = 0;
};
std::unique_ptr<Storage> store;

enum class Req : std::uint8_t { None, Select, Clear };
Req req = Req::None;
std::uint16_t req_id = 0;
std::uint8_t req_x = 0, req_y = 0;
State state = State::Off;
Params params;
int tint_override = -1;
unsigned retry = 0, phase = 0;
Addr actor_ = 0, actor_vtable = 0, actor_node = 0, actor_sid = 0, mgr_ = 0;

std::uint32_t R32(Addr a) { return *reinterpret_cast<std::uint32_t *>(a); }
std::uint8_t R8(Addr a) { return *reinterpret_cast<std::uint8_t *>(a); }
bool IsHeap(Addr p) { return memory::IsHeapPointer(p) && memory::Readable(p, 4); }
bool IsCode(Addr p) { return p >= 0x00100000u && p < 0x01000000u && !(p & 3u) && memory::Readable(p, 4); }
Addr StrcMgr() { return reinterpret_cast<Addr>(*reinterpret_cast<g_BsStrcMgr_t *>(g_BsStrcMgr_addr)); }
Addr BaseMgr() { return reinterpret_cast<Addr>(*reinterpret_cast<g_BaseMgr_t *>(g_BaseMgr_addr)); }

bool Record(Addr addr, unsigned len) {
    auto &s = *store;
    if (s.undo_count >= MaxUndo || s.undo_used + len > UndoBytes) return false;
    s.undo[s.undo_count++] = {addr, std::uint16_t(len), std::uint16_t(s.undo_used)};
    std::memcpy(s.undo_data + s.undo_used, reinterpret_cast<const void *>(addr), len);
    s.undo_used += (len + 3u) & ~3u;
    return true;
}
bool Put32(Addr addr, std::uint32_t v) {
    if (!Record(addr, 4)) return false;
    *reinterpret_cast<std::uint32_t *>(addr) = v;
    return true;
}
bool PutBlock(Addr addr, const std::uint8_t *data, unsigned len) {
    if (!Record(addr, len)) return false;
    std::memcpy(reinterpret_cast<void *>(addr), data, len);
    return true;
}
void RollBack() {
    if (!store) return;
    auto &s = *store;
    for (unsigned i = s.undo_count; i-- > 0;)
        std::memcpy(reinterpret_cast<void *>(s.undo[i].addr), s.undo_data + s.undo[i].off, s.undo[i].len);
}
void Forget() { store.reset(); actor_ = 0; }
// 書き戻さずに諦める時（建物が破棄中・場面が変わった）。ゲームのモデルは、差し替えた仮想表と TEV の写しを
// 破棄が終わるまで指し続けるので、領域はすぐに返さず、十分に後のフレームで返す。
// 待ちの間にもう一度諦めても前の領域を早く返さないよう、1 つずつ自分の残りフレームを持つ。
constexpr unsigned AbandonFrames = 600;
struct Abandoned {
    std::unique_ptr<Storage> store;
    unsigned frames;
};
std::vector<Abandoned> abandoned;
void Abandon() {
    if (store) abandoned.push_back({std::move(store), AbandonFrames});
    actor_ = 0;
}
void StepAbandoned() {
    for (auto &a : abandoned) --a.frames;
    abandoned.erase(std::remove_if(abandoned.begin(), abandoned.end(), [](const Abandoned &a) { return !a.frames; }),
                    abandoned.end());
}

// ---- 集める ----
Addr NodeOf(Addr proc) {
    const auto id = R32(proc + ProcessSlotId);
    const auto low = id & 0x3FFu;
    const auto slot = (id >= 0x400u && low < 0x200u) ? low + 0x200u : low;
    return BaseMgr() + NodeStride * slot;
}
// 位置も合う物を優先。家など位置の決まり方が違う建物は、その id が 1 体だけならそれを使う。
Addr FindActor(std::uint16_t id, std::uint8_t x, std::uint8_t y) {
    const auto mgr = StrcMgr();
    if (!IsHeap(mgr)) return 0;
    Addr only = 0;
    unsigned same = 0;
    for (auto list : StrcLists) {
        const auto count = R32(mgr + list), arr = R32(mgr + list + 8);
        if (!IsHeap(arr) || count > 0x100) continue;
        for (unsigned i = 0; i < count; ++i) {
            const Addr a = R32(arr + 4 * i);
            if (!IsHeap(a) || R8(a + ActorDestroying) || R8(a + ActorBuildingId) != id) continue;
            const auto *p = reinterpret_cast<const float *>(a + ActorPosition);
            if (int(p[0]) == int(32 * x + 16) && int(p[2]) == int(32 * y + 16)) return a;
            if (a != only) { only = a; ++same; }
        }
    }
    return same == 1 ? only : 0;
}
struct Gather { Addr models[MaxModels]; unsigned model_count = 0; Addr seen[16]; unsigned seen_count = 0; };
void AddModel(Gather &g, Addr m) {
    for (unsigned i = 0; i < g.model_count; ++i) if (g.models[i] == m) return;
    if (g.model_count < MaxModels) g.models[g.model_count++] = m;
}
void ScanObject(Gather &g, Addr obj, unsigned depth) {
    if (!memory::Readable(obj - 16, 16)) return;
    const auto size = R32(obj - 4); // ヒープの見出しの大きさ
    if (!size || size > 0x10000u || !memory::Readable(obj, size & ~3u)) return;
    for (unsigned off = 0; off + 4 <= size; off += 4) {
        const Addr v = R32(obj + off);
        if (!memory::IsHeapPointer(v)) continue;
        if (memory::IsClass(v, Model) || memory::IsClass(v, SkeletalModel)) { AddModel(g, v); continue; }
        if (depth >= 3 || !(memory::ClassStartsWith(v, HobjPrefix) || memory::IsClass(v, Flag))) continue;
        bool dup = false;
        for (unsigned i = 0; i < g.seen_count; ++i) dup = dup || g.seen[i] == v;
        if (!dup && g.seen_count < 16) { g.seen[g.seen_count++] = v; ScanObject(g, v, depth + 1); }
    }
}
// 役場なら、同じ管理役の下のふるさとチケットマシンも集める（役場からは指されていないので兄弟を探す）。
void GatherOfficeExtras(Gather &g, Addr actor) {
    if (!memory::IsClass(actor, Office)) return;
    const auto parent = R32(NodeOf(actor) + NodeParent);
    if (!IsHeap(parent)) return;
    Addr c = R32(parent + NodeFirstChild);
    for (unsigned n = 0; IsHeap(c) && n < 256; ++n) {
        const Addr proc = R32(c);
        if (memory::IsClass(proc, TicketMachine)) ScanObject(g, proc, 0);
        c = R32(c + NodeNextSibling);
    }
}
void GatherModels(Gather &g, Addr actor) {
    GatherOfficeExtras(g, actor);
    Addr stack[MaxProcs];
    unsigned top = 0, visited = 0;
    stack[top++] = actor;
    while (top && visited < MaxProcs) {
        const Addr p = stack[--top];
        ++visited;
        ScanObject(g, p, 0);
        Addr c = R32(NodeOf(p) + NodeFirstChild);
        for (unsigned n = 0; IsHeap(c) && n < 16 && top < MaxProcs; ++n) {
            const Addr child = R32(c);
            if (IsHeap(child)) stack[top++] = child;
            c = R32(c + NodeNextSibling);
        }
    }
}

// ---- TEV ----
enum class Plan { Skip, Free, Compact, Replace };
std::uint32_t *StageAt(std::uint8_t *block, unsigned i) { return reinterpret_cast<std::uint32_t *>(block + TevStage0 + TevStageBytes * i); }
bool PassesThrough(const std::uint32_t *s, Addr colour) {
    if (!(s[4] & 0xFFFFu) && (s[1] & 0xFu) == 0xFu && !(s[3] & 0xFu)) return true;
    if ((s[1] & 0xFFFFu) == 0x0EFDu && (s[3] & 0xFFFu) == 0x300u && (s[4] & 0xFFFFu) == 4u) {
        const auto sel = s[0] & 0xFFu;
        const auto index = (sel >= 1 && sel <= 5) ? 49 + sel : (sel >= 6 && sel <= 10) ? 38 + sel : 49;
        return (R32(colour + ResColours + 4 * index) >> 24) == 0xFFu;
    }
    return false;
}
// 最終段（段 5）を「前段と定数色 5 を混ぜる」にする。空き段が無ければ詰め、詰められなければ近似（定数は前乗算）。
Plan PlanBlock(std::uint8_t *b, Addr colour) {
    std::uint32_t stages[6][7];
    for (unsigned i = 0; i < 6; ++i) std::memcpy(stages[i], StageAt(b, i), TevStageBytes);
    const auto upd = *reinterpret_cast<std::uint32_t *>(b + TevUpdateWord);
    const auto bits = ((upd >> 8) & 0xFu) | ((upd >> 12) & 0xFu);
    Plan plan;
    std::uint32_t alpha[7];
    if (PassesThrough(stages[5], colour)) {
        plan = Plan::Free;
        std::memcpy(alpha, stages[5], sizeof(alpha));
    } else {
        int k = -1;
        for (int i = 4; i >= 0 && k < 0; --i) {
            bool clean = true;
            for (int j = i; j < 4; ++j) clean = clean && !((bits >> j) & 1u);
            if (clean && PassesThrough(stages[i], colour)) k = i;
        }
        if (k < 0) {
            auto *s5 = StageAt(b, 5);
            const auto src = s5[1];
            std::uint32_t base = 0xFu;
            for (unsigned n = 0; n < 3; ++n) if (((src >> (4 * n)) & 0xFu) == 0xDu) base = 0xDu;
            s5[0] = 5; s5[1] = (src & 0xFFFF0000u) | 0x0EE0u | base;
            s5[3] = (s5[3] & ~0xFFFu) | 0x030u; s5[4] = (s5[4] & 0xFFFF0000u) | 0x8u; s5[6] = 0;
            return Plan::Replace;
        }
        for (unsigned i = unsigned(k); i < 5; ++i) { // 段 k+1..5 を 1 つ前へ。見出しは位置に残す
            auto *d = StageAt(b, i);
            const auto header = d[2];
            std::memcpy(d, stages[i + 1], TevStageBytes);
            d[2] = header;
        }
        plan = Plan::Compact;
        const std::uint32_t pass[7] = {0, 0x0FFF0000u, 0, 0, 0, 0, 0};
        std::memcpy(alpha, pass, sizeof(alpha));
    }
    auto *s5 = StageAt(b, 5);
    s5[0] = 5;
    s5[1] = (alpha[1] & 0xFFFF0000u) | 0x0EFEu; // rgb (定数, 前段, 定数)
    s5[3] = (alpha[3] & ~0xFFFu) | 0x200u;      // rgb (色, 色, アルファ)
    s5[4] = (alpha[4] & 0xFFFF0000u) | 0x4u;    // rgb 補間
    s5[6] = 0;
    return plan;
}
unsigned TintNow() { return tint_override >= 0 ? unsigned(tint_override) : params.tint; }
// もとから半透明の材質か（ブレンドの式が RGB で ONE / ZERO 以外）。
bool BlendsAlready(Addr frag) {
    const auto blend = R32(frag + FragBlend);
    return !(((blend >> 16) & 0xFu) == 1u && ((blend >> 20) & 0xFu) == 0u);
}
// 自前の最終段を「元のアルファ × 定数アルファ」にする（tint なら色は定数色でスクリーン合成）。
void MakeAlphaScaled(std::uint8_t *b, bool tint) {
    auto *s5 = StageAt(b, 5);
    s5[0] = 5; s5[1] = tint ? 0x00EF0EEFu : 0x00EF000Fu;
    s5[3] = tint ? 0x010u : 0u; s5[4] = tint ? 0x00010008u : 0x00010000u; s5[6] = 0;
}
std::uint32_t Const5(bool premultiplied, unsigned tint) {
    const auto c = params.colour;
    if (!premultiplied) return (tint << 24) | (c & 0x00FFFFFFu);
    const auto r = (c & 0xFFu) * tint / 255u, g = ((c >> 8) & 0xFFu) * tint / 255u, b = ((c >> 16) & 0xFFu) * tint / 255u;
    return (tint << 24) | (b << 16) | (g << 8) | r;
}

bool ApplyMaterial(Addr m) {
    auto &s = *store;
    const Addr colour = R32(m + MatColour), tevres = R32(m + MatTev), frag = R32(m + MatFrag);
    if (!IsHeap(colour) || !IsHeap(tevres) || s.anim_count >= MaxMaterials || s.tev_used >= MaxMaterials) return false;
    const auto rel = R32(tevres + ResTevRel);
    if (!rel) return false;
    const Addr tev = tevres + ResTevRel + rel;
    auto *work = s.tev[s.tev_used];
    std::memcpy(work, reinterpret_cast<const void *>(tev), TevBytes);
    const auto plan = PlanBlock(work, colour);
    // もとから半透明の材質は、ブレンドを定数アルファにすると画素ごとのアルファが捨てられる。TEV でアルファに掛ける。
    const bool own_frag = frag == colour && R32(frag + FragCheckA) == 0x00E40100u && R32(frag + FragCheckB) == 0x803F0100u;
    const bool blended = IsHeap(frag) && memory::Readable(frag + FragBlend, 4) && BlendsAlready(frag);
    const bool scale_alpha = blended && (plan == Plan::Free || plan == Plan::Compact);
    if (scale_alpha) MakeAlphaScaled(work, true);
    if (colour != tevres) {
        // 共有の TEV: 写しを gohan の領域に置き、インスタンス専用の色の部分の未使用の欄から相対で指す。
        if (R32(colour + ResTevRel)) return false;
        const Addr dst = reinterpret_cast<Addr>(work);
        const auto lut = *reinterpret_cast<std::uint32_t *>(work + TevLutRel);
        if (lut) *reinterpret_cast<std::uint32_t *>(work + TevLutRel) = std::uint32_t(tev + TevLutRel + lut - (dst + TevLutRel));
        ++s.tev_used;
        if (!Put32(colour + ResTevRel, std::uint32_t(dst - (colour + ResTevRel))) || !Put32(m + MatTev, std::uint32_t(colour)))
            return false;
    } else if (!PutBlock(tev, work, TevBytes) || !Put32(colour + ResTevKey, 0)) {
        return false; // その建物専用のブロックはその場で書き、鍵を 0 に
    }
    auto &a = s.anim[s.anim_count];
    a.const5 = colour + ResConst5;
    a.premultiplied = plan == Plan::Replace || scale_alpha;
    a.alpha_in_const = scale_alpha;
    a.blend_colour = 0;
    if (!Put32(a.const5, scale_alpha ? (std::uint32_t(params.alpha) << 24) | (Const5(true, TintNow()) & 0x00FFFFFFu)
                                     : Const5(a.premultiplied, TintNow())))
        return false;
    // 透明度: この建物専用のフラグメント設定で、もとから不透明の材質だけ。深度は書いたままにする。
    if (own_frag && !blended) {
        if (Put32(frag + FragFbRead, 0) && Put32(frag + FragBlend, BlendConstAlpha) &&
            Put32(frag + FragBlendColour, std::uint32_t(params.alpha) << 24) && Put32(frag + ResFragKey, 0))
            a.blend_colour = frag + FragBlendColour;
        // 半透明にした材質は描画の層 1 にして、不透明の物を全部描いた後に描く。
        const Addr res = R32(m + MatResource);
        if (a.blend_colour && IsHeap(res) && memory::Readable(res + ResLayer, 4))
            Put32(res + ResLayer, (R32(res + ResLayer) & ~0xFFu) | TranslucentLayer);
    }
    ++s.anim_count;
    return true;
}
// 簡易の書き出し関数（事前のコマンドを流すだけ）は材質の変更を反映しないので、そのモデルだけ汎用の物へ。
void SwapActivator(Addr model) {
    auto &s = *store;
    const Addr act = R32(model + ModelActivator);
    if (!IsHeap(act) || s.vt_used >= MaxActivators) return;
    const Addr vt = R32(act);
    if (!IsCode(vt) || !memory::Readable(vt - 4, 24) || R32(vt + 12) != nwgfx_SimpleMaterialActivator_Activate_addr) return;
    auto *copy = s.vtables[s.vt_used++];
    for (unsigned j = 0; j < 6; ++j) copy[j] = R32(vt - 4 + 4 * j);
    copy[4] = std::uint32_t(gfx_MaterialActivator_Activate_addr); // 欄 3（copy[0] は型の情報）
    Put32(act, std::uint32_t(reinterpret_cast<Addr>(copy + 1)));
}
bool Alive() {
    if (!IsHeap(actor_) || StrcMgr() != mgr_) return false;
    return R32(actor_node) == actor_ && R32(actor_) == actor_vtable && R32(actor_ + ProcessSlotId) == actor_sid &&
           !R8(actor_ + ActorDestroying);
}
bool ApplyTo(Addr actor) {
    store = std::make_unique<Storage>();
    Gather g;
    GatherModels(g, actor);
    for (unsigned i = 0; i < g.model_count; ++i) {
        const Addr arr = R32(g.models[i] + ModelMaterials);
        if (!IsHeap(arr)) continue;
        for (unsigned k = 0; k < 32; ++k) {
            const Addr m = R32(arr + 4 * k);
            if (!memory::IsClass(m, Material)) break;
            ApplyMaterial(m);
        }
        SwapActivator(g.models[i]);
    }
    actor_ = actor;
    actor_vtable = R32(actor);
    actor_node = NodeOf(actor);
    actor_sid = R32(actor + ProcessSlotId);
    mgr_ = StrcMgr();
    return store->anim_count > 0;
}
void Animate() {
    auto &s = *store;
    phase += params.speed;
    const float t = float(phase % 1000u) * (6.2831853f / 1000.0f);
    int alpha = int(params.alpha) + int(std::sin(t) * float(params.wave));
    alpha = alpha < 0 ? 0 : alpha > 255 ? 255 : alpha;
    for (unsigned i = 0; i < s.anim_count; ++i) {
        auto &a = s.anim[i];
        if (a.alpha_in_const) {
            *reinterpret_cast<std::uint32_t *>(a.const5) = (std::uint32_t(alpha) << 24) | (Const5(true, TintNow()) & 0x00FFFFFFu);
            continue;
        }
        *reinterpret_cast<std::uint32_t *>(a.const5) = Const5(a.premultiplied, TintNow());
        if (a.blend_colour) *reinterpret_cast<std::uint32_t *>(a.blend_colour) = std::uint32_t(alpha) << 24;
    }
}
} // namespace

void Select(std::uint16_t id, std::uint8_t x, std::uint8_t y) { req_id = id; req_x = x; req_y = y; req = Req::Select; }
void Clear() { req = Req::Clear; }
void ClearNow() {
    if (state == State::Active && Alive()) { RollBack(); Forget(); }
    else if (state == State::Active) Abandon();
    else Forget();
    state = State::Off;
}
void SetParams(const Params &p) { params = p; if (!params.speed) params.speed = 1; }
const Params &GetParams() { return params; }
void SetStyle(std::uint32_t colour, int tint) { params.colour = colour & 0x00FFFFFFu; tint_override = tint; }
bool Current(std::uint16_t &id, std::uint8_t &x, std::uint8_t &y) {
    if (req != Req::Select && state != State::Active) return false;
    id = req_id; x = req_x; y = req_y;
    return true;
}
State GetState() { return state; }
unsigned MaterialCount() { return store ? store->anim_count : 0; }
bool Busy() { return req != Req::None || retry || state == State::Active || !abandoned.empty(); }

void Step() {
    StepAbandoned();
    if (req != Req::None) {
        const auto r = req;
        req = Req::None;
        ClearNow();
        retry = r == Req::Select ? RetryFrames : 0;
    }
    if (retry && state != State::Active) {
        --retry;
        if (!(retry & 3u) || retry + 1 == RetryFrames) {
            const auto actor = FindActor(req_id, req_x, req_y);
            if (actor && ApplyTo(actor)) {
                state = State::Active;
                retry = 0;
            } else {
                if (actor) RollBack();
                Forget();
                state = State::Failed;
            }
        }
    }
    if (state != State::Active) return;
    if (!Alive()) { Abandon(); state = State::Off; return; } // 場面が変わった・建物が消えた: 何も書かずに諦める
    Animate();
}
} // namespace gohan::game::highlight
