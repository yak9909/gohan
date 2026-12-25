#include "game/field_view.hpp"
#ifdef GOHAN_DEV
#include "game/field_flat_live.hpp"
#include "game/field_flat_rules.hpp"
#include "game/field_lists.hpp"
#include "game/field_orbit.hpp"
#include "game/field_view_rules.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/item_model.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <array>

namespace gohan::game::field_view {
namespace {
// 屋外の物の位置は、描く直前に「丸い場所か」を聞いてから、丸い座標へ移される。その問いの答えだけを「いいえ」にする。
// 位置・向き・逆の計算・粒の 7 か所をそろえて替える。問いの関数そのものは、カメラの動きや住民の旗も使うので替えない。
constexpr std::uint32_t AnswerNo = 0xE3A00000; // mov r0, #0
const PatchWord words[] = {
    {0x0052CDE8, AnswerNo, 0x9458F585}, // 位置
    {0x0052D1DC, AnswerNo, 0xA6C91332}, // 位置（奥ほど沈む方。カメラと人）
    {0x0052D0E4, AnswerNo, 0x18B614D3}, // 位置（その 2 つの間）
    {0x0052CC5C, AnswerNo, 0xEF2F7685}, // 位置と向きの行列
    {0x0052D0A0, AnswerNo, 0x23237394}, // 向きだけ
    {0x0052D3DC, AnswerNo, 0x4B90A509}, // 丸い座標から元の座標へ
    {0x0022AF8C, AnswerNo, 0xE9FB578C}, // 粒
};
PatchSet flat(NativePatchMemory(), words);

using Address = std::uintptr_t;
constexpr Address Camera = 0x00948DE8;      // 今の場面のカメラの管理役。場面が無い間は 0
constexpr Address Original = 0x00992520;    // 近い面・遠い面・縦の画角（度）・縦横比。場面を作る時に、ゲームがその場所の値を書く
constexpr Address LensClass = 0x008FF91C;   // 透視のレンズの仮想表
constexpr Address SetLens = 0x00549DA8;     // 4 つの値を入れ、次に描く時の計算し直しを頼む
constexpr Address TakeMatrix = 0x00748BC8;  // 頼まれていれば計算し直して、行列を返す
constexpr unsigned CoverFrames = 5;
constexpr unsigned LensOffset = 36, ValuesOffset = 0x94, LensBytes = 0xB0;
constexpr unsigned OutdoorRoom = 4;
constexpr CodeCheck Checks[] = {{SetLens, 96, 0x7FA6AACD}, {TakeMatrix, 104, 0x112BA213}};
bool lens_ready = false, wide = false;
float target = DefaultAngle * RadiansPerDegree; // メニューは、値を変えて決めるまで SetAngle を呼ばない
LensKeeper keeper;
Zoom zoom;
float look = 0; // 見せたい画角（ラジアン）

std::uint32_t Word(Address at) { return *reinterpret_cast<const std::uint32_t *>(at); }
float Real(Address at) { return *reinterpret_cast<const float *>(at); }

// ---- 平らな地面 ----
// 地面のモデルは、頂点が初めから丸く曲げてある。ファイルを読み終えて組み立てる前（頂点が別のメモリへ写される前）に平らに開き、
// 区画を輪に並べる行列は、奥行きへ並べる行列に替える。物を平らにする方と必ずそろえ、屋外にいる間は切り替えない。
constexpr Address LoadCell = 0x0018EC68;   // (モデルの置き場, 列, 行, 区画の番号) 読み込みを頼む。読み終わっていれば 1
constexpr Address CellMatrix = 0x004DBFE8; // (行列, 列, 行) 区画を並べる行列
constexpr Address UsesCurve = 0x005B40B4;  // (部屋) 丸い場所か
constexpr Address CurveValues = 0x009A55F4; // 半径、奥行き 1 あたりの角度
constexpr unsigned CellHolders = 8, HolderStride = 264, RowStride = 1848, HolderData = 8, CellsPerRow = 7;
constexpr float CellSize = 512;
LoadGate load_gate = nullptr;
field_flat_live::Report flat_report;
bool flat_reported = false;
bool flat_want = false, flat_live = false, flat_ready = false;

bool Curved() {
    return reinterpret_cast<int (*)(unsigned)>(UsesCurve)(*reinterpret_cast<const std::uint8_t *>(generated::g_CurrentRoomId_addr)) != 0;
}
void Open(Address holder, bool bridge) {
    const Address data = Word(holder + HolderData);
    if (!memory::IsHeapPointer(data) || !memory::Readable(data, 0x14)) return;
    const std::uint32_t size = Word(data + 12);
    if (!memory::Readable(data, size)) return;
    field_flat::Sheet sheet(reinterpret_cast<std::uint8_t *>(data), size);
    const field_flat::Curve curve{Real(CurveValues), Real(CurveValues + 4)};
    if (bridge && !sheet.OnShell(curve)) return;
    if (sheet.Flatten(curve))
        reinterpret_cast<generated::GpuCache_QueueFlushRange_t>(generated::GpuCache_QueueFlushRange_addr)(reinterpret_cast<const void *>(data), size);
}
__attribute__((noinline)) int LoadCellHook(Address models, unsigned column, unsigned row, int number) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    const bool inside = column < CellsPerRow && row < CellsPerRow;
    if (load_gate && inside && !load_gate(models, column, row)) return 0;
    const int done = hook.OriginalFunction<int>(models, column, row, number);
    const Address holder = models + CellHolders + RowStride * row + HolderStride * column;
    if (done && load_gate && inside && !Word(holder + HolderData)) return 0; // 読めなかった。このまま組み立てると止まる
    if (done && flat_live && inside && Curved()) Open(holder, false);
    return done;
}
// 橋のモデルは、丸みに乗った高さで作ってあり、ゲームは高さと奥行きを 0 にして回すだけで置く。平らな時は、モデルを開いて、奥行きへ置く。
void OpenBridge(Address holder) {
    if (flat_live && memory::IsHeapPointer(holder) && Curved()) Open(holder, true);
}
__attribute__((noinline)) int CellMatrixHook(float *matrix, int column, unsigned row) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (!flat_live || !Curved()) return hook.OriginalFunction<int>(matrix, column, row);
    const float flat_matrix[12] = {1, 0, 0, float(column) * CellSize, 0, 1, 0, 0, 0, 0, 1, float(row) * CellSize};
    __builtin_memcpy(matrix, flat_matrix, sizeof(flat_matrix));
    return 0;
}
const HookSpec flat_hooks[] = {{{LoadCell, 64, 0x55B5724A}, reinterpret_cast<Address>(LoadCellHook), HookKind::Mitm},
                               {{CellMatrix, 64, 0x665E646A}, reinterpret_cast<Address>(CellMatrixHook), HookKind::Mitm}};
HookBatch flat_batch(NativeHookBackend(), flat_hooks);
constexpr CodeCheck FlatCheck[] = {{UsesCurve, 40, 0x14959564}};

// ---- 画角に合わせて広げる物 ----
// 屋外のモジュール（読み込む場所は毎回変わる）は、背景の管理役の仮想表から見つける。位置はどれもモジュールの先頭から。
constexpr Address Background = 0x0094A80C; // 屋外の背景の管理役。屋外でない間は 0
constexpr unsigned CalcSlot = 0x24;        // 仮想表の中の、毎フレームの関数
constexpr std::uint32_t CalcCode = 0x4CEC8, SkySize = 0x4B548; // SkySize: 空の大きさ（float 3 つ）の番地が入っている語
struct Known { std::uint32_t offset, word; };
constexpr Known Marks[] = {{CalcCode, 0xE92D4FF0}, {0x4CD4C, 0xE92D4070}, {0x44C1C, 0xED9F1A8A}, {0x44C24, 0xED9F2A8A}, {0x44C34, 0xED9F8A87}, {0x4B3A4, 0xE59F019C}};
// 地形の区画を描く範囲は、注視点から左右 7・奥 8・手前 3 マス。モジュールのコードは書き込めないので、範囲の角を区画の番号に直す
// 本体の関数の方を替え、モジュールのこの 2 か所から呼ばれた時だけ、角を外へずらす。
constexpr std::uint32_t FarLeft = 0x44CD0, NearRight = 0x44CE0; // 呼んだ後に戻る所
constexpr int AcreSize = 512;
constexpr float SkyMargin = 1.05f; // 空は、映る幅より少し大きくする
constexpr float SkyTurned = 1.6f;  // 空の上下の位置は、元の見下ろす角に合わせてある。角を替える時は、ずれても画面を覆う大きさにする
// 上画面の 3D の命令を貯める所。2 面あり、1 面の大きさは決まっている。使った量は面ごとに +8。
constexpr Address SceneLists = 0x009C30B0;
constexpr unsigned SceneListStride = 20, SceneListBytes = 8;
constexpr std::uint32_t SceneListRoom = 0x96000;
// マスの物の置き場。空いている枠は 0 でない。
constexpr Address ThingSlots = 0x0098447C;
constexpr unsigned ThingCount = 550;
Reach reach_things, reach_land;
Address module = 0;
Extra things, land; // GohanFieldRange と GohanAcreOf が読む
unsigned until_cover = 0; // 次に計算し直すまでのフレーム

Address OutdoorModule() {
    const Address manager = Word(Background);
    if (!memory::IsHeapPointer(manager) || !memory::Readable(manager, 4)) return 0;
    const Address table = Word(manager);
    if (!memory::Readable(table + CalcSlot, 4)) return 0;
    const Address base = Word(table + CalcSlot) - CalcCode;
    if (base & 3) return 0;
    if (base == module) return base;
    for (const auto &m : Marks) if (!memory::Readable(base + m.offset, 4) || Word(base + m.offset) != m.word) return 0;
    return base;
}
// 書き込めない所に書くと、ゲームごと止まる。
bool Writable(Address at) {
    MemInfo info{};
    PageInfo page{};
    return R_SUCCEEDED(svcQueryMemory(&info, &page, at)) && (info.perm & MEMPERM_WRITE);
}
void PutReal(Address at, float value) {
    std::uint32_t word;
    static_assert(sizeof(word) == sizeof(value));
    __builtin_memcpy(&word, &value, 4);
    if (Word(at) == word || !Writable(at) || !NativePatchMemory().write(at, word)) return;
    NativePatchMemory().sync(at, 4);
}
// マスの物を作る・消す範囲を決めるゲームの関数の代わり。計算は同じで、things の分だけ広げる。
// range: 左・奥・右・手前のマスと、手前ほど左右を狭める割合。
extern "C" int GohanFieldRange(std::int32_t *range, const float *centre, float side, float back, float front, float cut) {
    back += things.back;
    front += things.front;
    cut = std::max(0.0f, cut + things.cut);
    const auto cell = reinterpret_cast<void (*)(std::int32_t *, std::int32_t *, const float *)>(generated::Field_WorldToCellXZ_addr);
    const float first[3] = {centre[0] - side - things.left, centre[1], centre[2] - back}, last[3] = {centre[0] + side + things.right, centre[1], centre[2] + front};
    cell(&range[0], &range[1], first);
    cell(&range[2], &range[3], last);
    const int depth = range[3] - range[1];
    const float slope = depth ? cut / float(depth) : 0.0f;
    __builtin_memcpy(&range[4], &slope, 4);
    return depth;
}
// 位置から区画の番号を出すゲームの関数の代わり。計算は同じ。
extern "C" void GohanAcreOf(std::int32_t *column, std::int32_t *row, const float *position) {
    const Address back_to = reinterpret_cast<Address>(__builtin_return_address(0));
    float x = position[0], z = position[2];
    if (module) {
        if (back_to == module + FarLeft) { x -= land.left; z -= land.back; }
        else if (back_to == module + NearRight) { x += land.right; z += land.front; }
    }
    const auto acre = [](float v) { return int(v) / AcreSize - (v < 0 ? 1 : 0); };
    *column = acre(x);
    *row = acre(z);
}
// 建物の実体の中: 位置、モデルの入れ物。入れ物の +4 が、行列を持つ節。
constexpr unsigned ActorPosition = 0x14, ActorModel = 0x8C, NodeMatrix = 0x4C;
constexpr std::uint32_t BridgeDraw = 0x13808; // 橋の描画の中で、下の関数から戻る所
constexpr Address SetMatrix = 0x004ED794, UpdateNode = 0x004ECFEC, NearCamera = 0x0068E0E0;
void PlaceBridge(Address actor) {
    const Address holder = actor + ActorModel, node = Word(holder + 4);
    if (!memory::IsHeapPointer(node) || !memory::Readable(node + NodeMatrix, 48)) return;
    const auto *now = reinterpret_cast<const float *>(node + NodeMatrix);
    if (now[7] != 0 || now[11] != 0) return; // 置き直した後と、普通の建物と同じ置き方の橋
    const auto *at = reinterpret_cast<const float *>(actor + ActorPosition);
    const float matrix[12] = {1, 0, 0, at[0], 0, 1, 0, 0, 0, 0, 1, at[2]};
    reinterpret_cast<void (*)(Address, const float *)>(SetMatrix)(holder, matrix);
    reinterpret_cast<void (*)(Address)>(UpdateNode)(holder);
}
// 建物が遠すぎて描かないかを答えるゲームの関数の代わり。元は、見ている所から奥へ far・手前へその半分を超えたら描かない。
// 画角も向きも見ない決め打ちなので、地面を描く範囲（と、大きな建物の分の余裕）まで広げる。
extern "C" int GohanTooFar(const float *position, int near_too, float size, float far) {
    const Address back_to = reinterpret_cast<Address>(__builtin_return_address(0));
    if (flat_live && module && back_to == module + BridgeDraw) PlaceBridge(reinterpret_cast<Address>(position) - ActorPosition);
    const Address context = Word(Camera);
    if (!context) return 0;
    constexpr float Big = 6 * Tile;
    const float away = position[2] - Real(Word(context + 0x1A4) + 0x2C);
    if (away < -std::max(far, Land.back + land.back + Big) || away > std::max(far / 2, Land.front + land.front + Big)) return 1;
    return near_too && reinterpret_cast<int (*)(const float *, float)>(NearCamera)(position, size) ? 1 : 0;
}
// 関数の先頭を「次の語の番地へ飛ぶ」に替える。
const PatchWord range_words[] = {{0x005940F8, std::uint32_t(reinterpret_cast<Address>(GohanFieldRange)), 0x28D43CDB}, {0x005940F4, 0xE51FF004, 0xF83B0570}, // ldr pc, [pc, #-4]
                                 {0x00307450, std::uint32_t(reinterpret_cast<Address>(GohanAcreOf)), 0x10997A3B}, {0x0030744C, 0xE51FF004, 0x2F862E7F},
                                 {0x006DBE5C, std::uint32_t(reinterpret_cast<Address>(GohanTooFar)), 0xF83B0570}, {0x006DBE58, 0xE51FF004, 0x8BF4798A}};
PatchSet range_patch(NativePatchMemory(), range_words);
constexpr CodeCheck RangeCheck[] = {{0x005940FC, 172, 0x0DE1A4D2}, {0x00307454, 132, 0x1E195937},
                                    {0x006DBE60, 108, 0x830E170A}, {NearCamera, 40, 0x8559B502}, {SetMatrix, 24, 0x004CDD62}, {UpdateNode, 24, 0xC8DBA8E7}};
bool range_ready = false;

bool Outdoors() {
    const int room = *reinterpret_cast<const std::uint8_t *>(generated::g_CurrentRoomId_addr);
    return reinterpret_cast<int (*)(unsigned, int)>(generated::Room_HasFlags_addr)(OutdoorRoom, room) != 0;
}
// 屋外の時だけ、そのカメラのレンズ。
Address CurrentLens() {
    const Address camera = Word(Camera);
    if (!camera || !memory::IsHeapPointer(camera) || !memory::Readable(camera + LensOffset, LensBytes)) return 0;
    const Address lens = camera + LensOffset;
    return Word(lens) == LensClass && Outdoors() ? lens : 0;
}
void Apply(bool want, float angle) {
    const Address lens = CurrentLens();
    Lens now{}, next{};
    float original = 0;
    if (lens) {
        const Address v = lens + ValuesOffset;
        now = {Real(v), Real(v + 4), Real(v + 8), Real(v + 24)};
        original = Real(Original + 8) * RadiansPerDegree;
    }
    if (!keeper.Next(lens, now, original, want, angle, next)) return;
    reinterpret_cast<void (*)(Address, float, float, float, float)>(SetLens)(lens, next.near_clip, next.far_clip, next.angle, next.aspect);
}
// 今のカメラ。平らにしている間は、丸みを無しで計算する。
bool ReadView(View &out, float &yaw) {
    field_orbit::Views views;
    if (!field_orbit::Read(views)) return false;
    const auto &pose = views.now;
    out = {views.ground, views.at_y, views.at_y + pose.distance * std::sin(pose.pitch), pose.distance * std::cos(pose.pitch), 0, 0};
    if (Curved() && !flat_live) out.radius = Real(CurveValues), out.degrees = Real(CurveValues + 4);
    yaw = pose.yaw;
    return true;
}
// 映る広さに合わせる。width: 映る幅の倍率。turned: カメラを回している・平らにしている。どちらも無ければ、全部元の値へ戻す。
void Widen(float width, bool turned, float shown = 0) {
    const bool any = width > 1 || turned;
    const Address now = OutdoorModule();
    if (now != module || !any) reach_things.Restart(), reach_land.Restart(); // 場面が変わった。新しいモジュールの値は元のまま
    module = now;
    static float want_things = 1, want_land = 1;
    if (!now || !any) {
        things = land = {};
        want_things = want_land = 1;
        until_cover = 0;
    } else {
        constexpr std::uint32_t Full = 1000;
        static std::uint32_t slots = 0;
        std::uint32_t commands = 0;
        for (unsigned i = 0; i < 2; ++i) commands = std::max(commands, Word(SceneLists + SceneListStride * i + SceneListBytes));
        commands = std::uint32_t(std::uint64_t(commands) * Full / SceneListRoom);
        reach_land.Step(want_land, commands, Full);
        reach_things.Step(want_things, std::max(commands, slots), Full);
        // カメラはゆっくりしか動かないので、数フレームごとでよい。
        if (!until_cover--) {
            until_cover = CoverFrames;
            unsigned free = 0;
            for (unsigned i = 0; i < ThingCount; ++i) free += Word(ThingSlots + i * 4) != 0;
            slots = (ThingCount - free) * Full / ThingCount;
            View view;
            float yaw = 0;
            const Address lens = CurrentLens();
            if (lens && ReadView(view, yaw)) {
                const float angle = width > 1 ? shown : Real(Original + 8) * RadiansPerDegree, aspect = Real(lens + ValuesOffset + 24);
                want_things = WantOf(CoverOf(view, angle, aspect).back, Things);
                want_land = WantOf(CoverOf(view, angle, aspect, false).back, Land);
                things = ExtraOf(view, angle, yaw, aspect, Things, LimitOf(reach_things.Now(), Things));
                land = ExtraOf(view, angle, yaw, aspect, Land, LimitOf(reach_land.Now(), Land));
            } else things = land = {};
        }
    }
    if (!now) return;
    if (const Address size = Word(now + SkySize); !(size & 3) && memory::Readable(size, 12)) {
        const float sky = !any ? 1 : std::max(width * SkyMargin, turned ? SkyTurned : 1.0f);
        PutReal(size, sky);
        PutReal(size + 4, sky);
    }
    if (range_ready && range_patch.IsApplied() != any) range_patch.Set(any);
}
} // namespace

void Wire() {
    flat_ready = VerifyNative(FlatCheck) && flat.Wire() == Result::Ok && flat_batch.Wire() == Result::Ok;
    range_ready = VerifyNative(RangeCheck) && range_patch.Wire() == Result::Ok;
    item_model::SetPlaced(OpenBridge);
    field_flat_live::Wire();
    lens_ready = IsSupportedTitle() && VerifyCode(NativeHookBackend(), Checks);
    if (!field_lists::Wire()) range_ready = false; // 一覧があふれるので、範囲は広げない
}
bool CanGate() { return flat_ready; }
void SetLoadGate(LoadGate gate) { load_gate = gate; }
Result SetFlat(bool on) {
    if (!flat_ready) return Result::Unsupported;
    flat_want = on;
    return Result::Ok;
}
bool FlatActive() { return flat_want; }
bool FlatWaiting() { return flat_want != flat_live; }
bool FlatNeedsMove() { return FlatWaiting() && Word(Background) && !field_flat_live::Busy() && !field_flat_live::Can(); }
bool TakeFlatReport(field_flat_live::Report &out) {
    if (!flat_reported) return false;
    flat_reported = false;
    out = flat_report;
    return true;
}
bool FlatChanging() { return field_flat_live::Busy(); }
Result SetWide(bool on) {
    if (!lens_ready) return Result::Unsupported;
    wide = on;
    return Result::Ok;
}
bool WideActive() { return wide; }
void SetAngle(int degrees) { target = float(degrees) * RadiansPerDegree; }
void SetLook(int degrees) { look = float(degrees) * RadiansPerDegree; }
void Step() {
    // 地面と建物は、入る時に 1 度だけ組み立てる。村にいる時は、その場で置き直す。ほかの屋外では、出るまで待つ。
    if (flat_ready && FlatWaiting()) {
        const bool away = !Curved() && !Word(Background), here = !away && !load_gate && field_flat_live::Can();
        if ((away || here) && flat.Set(flat_want) == Result::Ok) {
            field_orbit::SetStraight(flat_live = flat_want);
            if (here) field_flat_live::Start(flat_live);
        }
    }
    if (field_flat_live::Step(flat_report)) flat_reported = true;
    field_lists::Enlarge();
    if (!lens_ready) return;
    const bool here = CurrentLens() != 0;
    const float original = here ? Real(Original + 8) * RadiansPerDegree : 0, rest = wide ? target : original;
    const float near = here ? zoom.Step(rest, look) : (zoom.Clear(), 0.0f); // 0 なら、寄っていない
    const float angle = near ? near : target;
    Apply(wide || near, angle);
    Widen((wide || near) && here ? WidthOf(angle, original) : 1, here && field_orbit::Active(), angle);
}
bool Crowded() { return (wide || field_orbit::Active()) && (reach_things.Held() || reach_land.Held()); }
void Shutdown() {
    if (lens_ready) { Apply(false, target); Widen(1, false); }
    look = 0;
    zoom.Clear();
    field_flat_live::Shutdown();
    load_gate = nullptr;
    range_patch.Shutdown();
    range_ready = false;
    field_lists::Restore();
    item_model::SetPlaced(nullptr);
    wide = lens_ready = false;
    flat_want = flat_live = flat_ready = false;
    flat_batch.Shutdown();
    flat.Shutdown();
}
} // namespace gohan::game::field_view
#endif
