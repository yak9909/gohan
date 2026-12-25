#include "game/field_orbit.hpp"
#ifdef GOHAN_DEV
#include "game/field_camera.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/room_camera.hpp"

namespace gohan::game::field_orbit {
namespace {
using namespace generated;
using Camera = AcnlRoomCameraPrefix;
constexpr unsigned OutdoorRoom = 4;
constexpr std::uint8_t ModeNormal = 0; // プレイヤーを追う普段の見せ方。会話・調べる・持ち物などは別の番号
constexpr std::uintptr_t CurveValues = 0x009A55F4; // 半径、奥行き 1 あたりの角度
bool enabled = false, straight = false, seen = false;
Input input;
Orbit orbit;
Views views;
const Camera *owned = nullptr;

bool Outdoors() {
    const int room = *reinterpret_cast<const std::uint8_t *>(g_CurrentRoomId_addr);
    return reinterpret_cast<int (*)(unsigned, int)>(Room_HasFlags_addr)(OutdoorRoom, room) != 0;
}
// 屋外のカメラの更新のたびに、ゲームが角・向き・距離を入れた後、目の位置を作る前に呼ばれる。
void Update(Camera *camera) {
    if (!Outdoors()) { seen = false; return; }
    if (camera != owned) { orbit.Clear(); owned = camera; } // 場面が変わったら、元の向きから
    // ゲームは、寄せている間は途中の値を、そうでなければ目標の値を、毎回入れ直す。
    // エディターがカメラを動かしている間だけは入れ直さないので、自分が前に書いた値を読まないよう、目標の方を使う。
    const bool editor = field_camera::Following(), moving = camera->interpolationId != -1 && !editor;
    const Pose original = moving ? Pose{FromUnits(camera->polar), FromUnits(camera->yaw), camera->distance}
                                 : Pose{FromUnits(camera->targetPolar), FromUnits(camera->targetYaw), camera->targetDistance};
    const float at_y = camera->base[1] + camera->offset[1];
    const auto *curve = reinterpret_cast<const float *>(CurveValues);
    const Pose base = straight ? Straighten(original, at_y, {curve[0], curve[1]}) : original;
    orbit.Step(input, enabled && !editor && camera->mode == ModeNormal && camera->requestedMode == ModeNormal && !camera->inputBlocked, base);
    const Pose now = orbit.Apply(base);
    views = {now, original, camera->base[1], at_y};
    seen = true;
    if (!straight && !orbit.Moved() && !editor) return; // ゲームの値のまま
    camera->polar = ToUnits(now.pitch);
    camera->yaw = ToUnits(now.yaw);
    camera->distance = now.distance;
}
} // namespace

void Wire() { room_camera::SetOutdoor(Update); }
void Enable(bool on) {
    enabled = on;
    if (!on) input = {};
}
void SetInput(const Input &value) { input = value; }
void SetStraight(bool on) { straight = on; }
bool Active() { return seen && (straight || orbit.Moved()); }
bool Read(Views &out) {
    out = views;
    return seen && Outdoors();
}
void Shutdown() {
    room_camera::SetOutdoor(nullptr);
    enabled = straight = seen = false;
    orbit.Clear();
}
} // namespace gohan::game::field_orbit
#endif
