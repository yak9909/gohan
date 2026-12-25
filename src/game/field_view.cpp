#include "game/field_view.hpp"
#ifdef GOHAN_DEV
#include "game/field_flat_rules.hpp"
#include "game/field_orbit.hpp"
#include "game/field_view_rules.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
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
constexpr unsigned CoverFrames = 4;
constexpr unsigned LensOffset = 36, ValuesOffset = 0x94, LensBytes = 0xB0;
constexpr unsigned OutdoorRoom = 4;
constexpr CodeCheck Checks[] = {{SetLens, 96, 0x7FA6AACD}, {TakeMatrix, 104, 0x112BA213}};
bool lens_ready = false, wide = false;
float target = DefaultAngle * RadiansPerDegree; // メニューは、値を変えて決めるまで SetAngle を呼ばない
LensKeeper keeper;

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
bool flat_want = false, flat_live = false, flat_ready = false;

bool Curved() {
    return reinterpret_cast<int (*)(unsigned)>(UsesCurve)(*reinterpret_cast<const std::uint8_t *>(generated::g_CurrentRoomId_addr)) != 0;
}
void OpenCell(Address holder) {
    const Address data = Word(holder + HolderData);
    if (!memory::IsHeapPointer(data) || !memory::Readable(data, 0x14)) return;
    const std::uint32_t size = Word(data + 12);
    if (!memory::Readable(data, size)) return;
    field_flat::Sheet sheet(reinterpret_cast<std::uint8_t *>(data), size);
    if (sheet.Flatten({Real(CurveValues), Real(CurveValues + 4)}))
        reinterpret_cast<generated::GpuCache_QueueFlushRange_t>(generated::GpuCache_QueueFlushRange_addr)(reinterpret_cast<const void *>(data), size);
}
__attribute__((noinline)) int LoadCellHook(Address models, unsigned column, unsigned row, int number) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    const int done = hook.OriginalFunction<int>(models, column, row, number);
    if (done && flat_live && column < CellsPerRow && row < CellsPerRow && Curved()) OpenCell(models + CellHolders + RowStride * row + HolderStride * column);
    return done;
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
Reach reach;
Address module = 0;
Extra extra;            // GohanFieldRange と GohanAcreOf が読む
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
// マスの物を作る・消す範囲を決めるゲームの関数の代わり。計算は同じで、extra の分だけ広げる。
// range: 左・奥・右・手前のマスと、手前ほど左右を狭める割合。
extern "C" int GohanFieldRange(std::int32_t *range, const float *centre, float side, float back, float front, float cut) {
    back += extra.back;
    front += extra.front;
    cut += extra.cut;
    const auto cell = reinterpret_cast<void (*)(std::int32_t *, std::int32_t *, const float *)>(generated::Field_WorldToCellXZ_addr);
    const float first[3] = {centre[0] - side - extra.left, centre[1], centre[2] - back}, last[3] = {centre[0] + side + extra.right, centre[1], centre[2] + front};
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
        if (back_to == module + FarLeft) { x -= extra.left; z -= extra.back; }
        else if (back_to == module + NearRight) { x += extra.right; z += extra.front; }
    }
    const auto acre = [](float v) { return int(v) / AcreSize - (v < 0 ? 1 : 0); };
    *column = acre(x);
    *row = acre(z);
}
// 関数の先頭を「次の語の番地へ飛ぶ」に替える。
const PatchWord range_words[] = {{0x005940F8, std::uint32_t(reinterpret_cast<Address>(GohanFieldRange)), 0x28D43CDB}, {0x005940F4, 0xE51FF004, 0xF83B0570}, // ldr pc, [pc, #-4]
                                 {0x00307450, std::uint32_t(reinterpret_cast<Address>(GohanAcreOf)), 0x10997A3B}, {0x0030744C, 0xE51FF004, 0x2F862E7F}};
PatchSet range_patch(NativePatchMemory(), range_words);
constexpr CodeCheck RangeCheck[] = {{0x005940FC, 172, 0x0DE1A4D2}, {0x00307454, 132, 0x1E195937}};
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
void Apply(bool want) {
    const Address lens = CurrentLens();
    Lens now{}, next{};
    float original = 0;
    if (lens) {
        const Address v = lens + ValuesOffset;
        now = {Real(v), Real(v + 4), Real(v + 8), Real(v + 24)};
        original = Real(Original + 8) * RadiansPerDegree;
    }
    if (!keeper.Next(lens, now, original, want, target, next)) return;
    reinterpret_cast<void (*)(Address, float, float, float, float)>(SetLens)(lens, next.near_clip, next.far_clip, next.angle, next.aspect);
}
// 今のカメラから、範囲に足す分を出す。カメラはゆっくりしか動かないので、数フレームごとでよい。
bool ReadExtra(float angle, float original, float aspect, Extra &out) {
    field_orbit::Views views;
    if (!field_orbit::Read(views)) return false;
    const auto view = [&](const field_orbit::Pose &pose, bool round) {
        View v{views.ground, views.at_y, views.at_y + pose.distance * std::sin(pose.pitch), pose.distance * std::cos(pose.pitch), 0, 0};
        if (round) v.radius = Real(CurveValues), v.degrees = Real(CurveValues + 4);
        return v;
    };
    // ゲームの元の範囲は、丸い場所で元のカメラが見る広さに合わせてある。
    const bool curved = Curved();
    out = ExtraOf(view(views.now, curved && !flat_live), angle, views.now.yaw, view(views.original, curved), original, aspect);
    return true;
}
// 映る広さに合わせる。width: 映る幅の倍率。turned: カメラを回している・平らにしている。どちらも無ければ、全部元の値へ戻す。
void Widen(float width, bool turned) {
    const bool any = width > 1 || turned;
    const Address now = OutdoorModule();
    if (now != module) reach.Restart(); // 場面が変わった。新しいモジュールの値は元のまま
    module = now;
    if (!now) { extra = {}; until_cover = 0; return; }
    std::uint32_t used = 0;
    for (unsigned i = 0; i < 2; ++i) used = std::max(used, Word(SceneLists + SceneListStride * i + SceneListBytes));
    if (!any) reach.Restart();
    const float share = !any ? 0 : reach.Step(Reach::Most, used, SceneListRoom) - 1;
    static Extra whole;
    if (!any) { whole = {}; until_cover = 0; }
    else if (!until_cover--) {
        const Address lens = CurrentLens();
        const float original = Real(Original + 8) * RadiansPerDegree;
        if (!lens || !ReadExtra(width > 1 ? target : original, original, Real(lens + ValuesOffset + 24), whole)) whole = {};
        until_cover = CoverFrames;
    }
    extra = {whole.left * share, whole.right * share, whole.back * share, whole.front * share, whole.cut * share};
    if (const Address size = Word(now + SkySize); !(size & 3) && memory::Readable(size, 12)) {
        const float sky = !any ? 1 : std::max(width * SkyMargin, turned ? SkyTurned : 1.0f);
        PutReal(size, sky);
        PutReal(size + 4, sky);
    }
    const bool widen = share > 0;
    if (range_ready && range_patch.IsApplied() != widen) range_patch.Set(widen);
}
} // namespace

void Wire() {
    flat_ready = VerifyNative(FlatCheck) && flat.Wire() == Result::Ok && flat_batch.Wire() == Result::Ok;
    range_ready = VerifyNative(RangeCheck) && range_patch.Wire() == Result::Ok;
    lens_ready = IsSupportedTitle() && VerifyCode(NativeHookBackend(), Checks);
}
Result SetFlat(bool on) {
    if (!flat_ready) return Result::Unsupported;
    flat_want = on;
    return Result::Ok;
}
bool FlatActive() { return flat_want; }
bool FlatWaiting() { return flat_want != flat_live; }
Result SetWide(bool on) {
    if (!lens_ready) return Result::Unsupported;
    wide = on;
    return Result::Ok;
}
bool WideActive() { return wide; }
void SetAngle(int degrees) { target = float(degrees) * RadiansPerDegree; }
void Step() {
    // 屋外の地面は、入る時に 1 度だけ組み立てる。途中で替えると、曲がった地面と平らな物が混ざる。
    if (flat_ready && FlatWaiting() && !Curved() && !Word(Background) && flat.Set(flat_want) == Result::Ok) field_orbit::SetStraight(flat_live = flat_want);
    if (!lens_ready) return;
    Apply(wide);
    const bool here = CurrentLens() != 0;
    Widen(wide && here ? WidthOf(target, Real(Original + 8) * RadiansPerDegree) : 1, here && field_orbit::Active());
}
bool Crowded() { return (wide || field_orbit::Active()) && reach.Held(); }
void Shutdown() {
    if (lens_ready) { Apply(false); Widen(1, false); }
    range_patch.Shutdown();
    range_ready = false;
    wide = lens_ready = false;
    flat_want = flat_live = flat_ready = false;
    flat_batch.Shutdown();
    flat.Shutdown();
}
} // namespace gohan::game::field_view
#endif
