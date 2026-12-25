#include "game/field_view.hpp"
#ifdef GOHAN_DEV
#include "game/field_view_rules.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"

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
constexpr unsigned LensOffset = 36, ValuesOffset = 0x94, LensBytes = 0xB0;
constexpr unsigned OutdoorRoom = 4;
constexpr CodeCheck Checks[] = {{SetLens, 96, 0x7FA6AACD}, {TakeMatrix, 104, 0x112BA213}};
bool lens_ready = false, wide = false;
float target = DefaultAngle * RadiansPerDegree; // メニューは、値を変えて決めるまで SetAngle を呼ばない
LensKeeper keeper;

std::uint32_t Word(Address at) { return *reinterpret_cast<const std::uint32_t *>(at); }
float Real(Address at) { return *reinterpret_cast<const float *>(at); }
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
} // namespace

void Wire() {
    flat.Wire();
    lens_ready = IsSupportedTitle() && VerifyCode(NativeHookBackend(), Checks);
}
Result SetFlat(bool on) { return flat.Set(on); }
bool FlatActive() { return flat.IsApplied(); }
Result SetWide(bool on) {
    if (!lens_ready) return Result::Unsupported;
    wide = on;
    return Result::Ok;
}
bool WideActive() { return wide; }
void SetAngle(int degrees) { target = float(degrees) * RadiansPerDegree; }
void Step() { if (lens_ready) Apply(wide); }
void Shutdown() {
    if (lens_ready) Apply(false);
    wide = lens_ready = false;
    flat.Shutdown();
}
} // namespace gohan::game::field_view
#endif
