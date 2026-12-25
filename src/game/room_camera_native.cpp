#include "game/room_camera.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/indoor_module.hpp"
#include "game/memory.hpp"
#include "game/room_camera_rules.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstddef>
#include <cstring>
#include <type_traits>

// フックの元の関数を呼ぶ入口。同梱の CTRPF の OriginalFunction は float を返す関数では通らない。
extern "C" void *__ctrpfHookCtx__GetCallerCode(CTRPluginFramework::HookContext *);

// ゲームはプレイヤーの更新の中で十字キーを見てカメラの段を変え、カメラの更新の中で「目標の値」を実際の値へ写す。
// 前者を自前の連続した操作に、後者の直前の目標を自前の値に替える。カメラの基準の追従・目の位置・壁の透過はゲームに任せる。
namespace gohan::game::room_camera {
namespace {
using namespace generated;
using Camera = AcnlRoomCameraPrefix;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(offsetof(Camera, base) == 4 && offsetof(Camera, offset) == 16 && offsetof(Camera, polar) == 28 &&
              offsetof(Camera, yaw) == 30 && offsetof(Camera, distance) == 32);
static_assert(offsetof(Camera, mode) == 242 && offsetof(Camera, requestedMode) == 243 && offsetof(Camera, targetOffset) == 288 &&
              offsetof(Camera, targetPolar) == 300 && offsetof(Camera, targetDistance) == 304);
static_assert(offsetof(Camera, interpolationId) == 309 && offsetof(Camera, profileIds) == 316 &&
              offsetof(Camera, transitionFrame) == 340 && offsetof(Camera, verticalIndex) == 425 &&
              offsetof(Camera, inputBlocked) == 442);
static_assert(sizeof(RoomCameraProfile20) == sizeof(rules::Profile));
constexpr std::uint8_t ModeRoom = 0, ModeDecorate = 25;
constexpr std::uint32_t HouseFlags = 0x108, HouseKinds = 0xC0; // 部屋の旗: 家の中の部屋だけが両方を満たす
constexpr float PadFull = 156.0f;

bool wired = false, enabled = false;
Gate gate;
void (*outdoor)(Camera *) = nullptr;
unsigned revision = 0; // ON・OFF のたびに進める。同じ部屋でも ON にし直したら今の向きから始める

// 動かしているカメラと、その時の場所。
const Camera *owned = nullptr;
std::uintptr_t scene = 0;
std::uint8_t room = 0;
unsigned seen_revision = 0;
bool live = false, applied = false, input_seen = false;
rules::State control{};
rules::Pan pan{};

Camera *Current() { return *reinterpret_cast<vc_CAMERA1_t *>(vc_CAMERA1_addr); }
std::uint8_t RoomId() { return *reinterpret_cast<const g_CurrentRoomId_t *>(g_CurrentRoomId_addr); }
std::uintptr_t Scene() { return *reinterpret_cast<const std::uintptr_t *>(g_FgobjProc_addr); }
bool GameInputBlocked() { return CALL(applet_ErrEulaMgr_IsInputBlocked)(); }

void StopVelocity() {
    control.yaw_velocity = control.zoom_velocity = 0.0f;
    input_seen = false;
}
void Clear() {
    StopVelocity();
    pan = {};
    live = applied = false;
}
bool InHouse(const Camera *camera) {
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(camera)) || camera != Current()) return false;
    const unsigned id = RoomId();
    if (id >= std::extent_v<g_RoomFlagTable_t>) return false;
    const auto flags = (*reinterpret_cast<const g_RoomFlagTable_t *>(g_RoomFlagTable_addr))[id];
    return (flags & HouseFlags) == HouseFlags && (flags & HouseKinds);
}
bool SameContext(const Camera *camera) {
    return live && camera == owned && RoomId() == room && Scene() == scene;
}
bool RoomMode(const Camera *camera) {
    return (camera->mode == ModeRoom || camera->mode == ModeDecorate) && camera->mode == camera->requestedMode;
}
// 部屋の移動などの寄せの前半は動かさない（ゲームの元の条件と同じ）。
bool InputAllowed(const Camera *camera) {
    if (!RoomMode(camera) || camera->inputBlocked || gate.menu_visible) return false;
    if (camera->interpolationId == -1) return true;
    if (camera->interpolationId < 0) return false;
    const auto *record = CALL(CameraInterpolation_GetRecord)(camera->interpolationId);
    return record->duration * 0.5f <= camera->transitionFrame;
}
const std::uint32_t *HeldKeys() {
    const auto *manager = *reinterpret_cast<const g_SeadControllerMgr_t *>(g_SeadControllerMgr_addr);
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(manager)) || !manager->controller_count || !manager->controllers ||
        !manager->controllers[0])
        return nullptr;
    return reinterpret_cast<const std::uint32_t *>(&manager->controllers[0]->base.held);
}
void EnsureContext(const Camera *camera) {
    if (SameContext(camera) && seen_revision == revision) return;
    owned = camera;
    room = RoomId();
    scene = Scene();
    seen_revision = revision;
    control = {0.0f, 0.0f, 1.0f, camera->yaw}; // 今の向きから、ゲームの普通の距離で始める
    pan = {};
    live = true;
    applied = input_seen = false;
}
void ApplyProfile(Camera *camera, const rules::Profile &profile) {
    alignas(8) RoomCameraProfile20 value;
    std::memcpy(&value, &profile, sizeof(value));
    CALL(CameraGame_ApplyProfile)(camera, &value);
}
// 左右 12 段・上下 3 段のゲームの値へ戻す。
void RestoreNativeProfile(Camera *camera) {
    const auto *ids = camera->profileIds;
    if (!memory::Readable(reinterpret_cast<std::uintptr_t>(ids), 3)) return;
    alignas(8) RoomCameraProfile20 value;
    CALL(CameraGame_CopyProfileWithYaw)(
        camera, &value, ids[camera->verticalIndex < 3 ? camera->verticalIndex : 1], nullptr);
    CALL(CameraGame_ApplyProfile)(camera, &value);
}

// ---- フック ----
__attribute__((noinline)) unsigned ControlSteps(Camera *camera) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (!enabled || !InHouse(camera)) return hook.OriginalFunction<unsigned>(camera);
    if (!InputAllowed(camera)) {
        StopVelocity();
        return 0;
    }
    EnsureContext(camera);
    const auto *held = gate.list_open ? &gate.list_held : HeldKeys();
    const bool blocked = !gate.list_open && GameInputBlocked();
    rules::Step(control, held && !blocked ? *held : 0);
    // 模様替えの間はプレイヤーが動かないので、スライドパッドを注視点の移動に使う。
    // 読むのは遮断の前の生の値なので、ほかの画面がスライドパッドを使っている間は自分で除く。
    if (camera->mode == ModeDecorate && held && !blocked && !gate.pad_blocked && indoor_module::EditorOpen()) {
        circlePosition pad{};
        hidCircleRead(&pad);
        const float sine = CALL(AngleU16_Sin)(control.yaw);
        const float cosine = CALL(AngleU16_Cos)(control.yaw);
        rules::MovePan(pan, pad.dx / PadFull, pad.dy / PadFull, sine, cosine);
    }
    input_seen = true;
    return 0;
}
// 寄せ終わりの割合を S0 で返す。呼び元はそれを見て壁の透過を切り替える。
__attribute__((noinline)) float ApplyTarget(Camera *camera) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    const bool house = InHouse(camera), mode = house && RoomMode(camera);
    bool apply = false;
    if (!house || (live && !SameContext(camera))) Clear();
    if (enabled && mode && !camera->inputBlocked) {
        EnsureContext(camera);
        if (!input_seen) StopVelocity(); // プレイヤーの更新が操作を受けないフレーム
        ApplyProfile(camera, rules::Sample(control));
        applied = apply = true;
    } else {
        StopVelocity();
        if (!enabled && SameContext(camera)) {
            if (!mode) Clear(); // ほかの見せ方へ移ったカメラは、ゲームが自分の値を持っている
            else if (!camera->inputBlocked) {
                if (applied) RestoreNativeProfile(camera);
                Clear();
            }
        }
    }
    input_seen = false;
    const float fraction = reinterpret_cast<CameraGame_ApplyTarget_t>(__ctrpfHookCtx__GetCallerCode(&hook))(camera);
    if (outdoor && !house) outdoor(camera);
    if (apply) {
        // 動きは自前で滑らかにしてあるので、ゲームの寄せを重ねると遅れる。目標をそのまま実際の値にする。
        std::memcpy(camera->offset, camera->targetOffset, sizeof(camera->offset));
        camera->polar = camera->targetPolar;
        camera->yaw = camera->targetYaw;
        camera->distance = camera->targetDistance;
        if (camera->mode == ModeDecorate) { // 基準の位置は元の処理が毎フレーム作り直す
            camera->base[0] += pan.x;
            camera->base[2] += pan.z;
        }
    }
    return fraction;
}
const HookSpec hooks[] = {
    // 2 語目は屋外のカメラ（field_camera）が村の中で書き換える。フックが使うのは 1 語目だけ。
    {{RoomCameraApply_addr, RoomCameraApply_len, RoomCameraApply_crc32}, reinterpret_cast<std::uintptr_t>(ApplyTarget), HookKind::Mitm},
    {{RoomCameraControl_addr, RoomCameraControl_len, RoomCameraControl_crc32}, reinterpret_cast<std::uintptr_t>(ControlSteps), HookKind::Mitm},
};
const CodeCheck checks[] = {
    {RoomCameraCall0_addr, RoomCameraCall0_len, RoomCameraCall0_crc32},
    {RoomCameraCall1_addr, RoomCameraCall1_len, RoomCameraCall1_crc32},
    {RoomCameraCall2_addr, RoomCameraCall2_len, RoomCameraCall2_crc32},
    {RoomCameraCall3_addr, RoomCameraCall3_len, RoomCameraCall3_crc32},
    {RoomCameraCall4_addr, RoomCameraCall4_len, RoomCameraCall4_crc32},
    {RoomCameraCall5_addr, RoomCameraCall5_len, RoomCameraCall5_crc32},
};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    if (!VerifyNative(checks)) return Result::Unsupported;
    const auto result = batch.Wire();
    wired = result == Result::Ok;
    return result;
}
void Enable(bool on) {
    if (enabled == (on && wired)) return;
    enabled = on && wired;
    ++revision;
}
void SetGate(const Gate &value) { gate = value; }
void SetOutdoor(void (*update)(AcnlRoomCameraPrefix *)) { outdoor = update; }
void Shutdown() {
    if (auto *camera = Current(); wired && applied && InHouse(camera) && SameContext(camera) && RoomMode(camera) && !camera->inputBlocked)
        RestoreNativeProfile(camera);
    Clear();
    enabled = false;
    batch.Shutdown();
    wired = false;
}
#undef CALL
} // namespace gohan::game::room_camera
