#include "game/field_camera.hpp"
#include "game/field_caves.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/patch_set.hpp"
#include "game/player.hpp"

namespace gohan::game::field_camera {
namespace {
using namespace generated;
constexpr std::uint32_t CameraBase = 4;     // float x, y, z: 基準位置（注視点はこの先）
constexpr std::uint32_t PlayerPosition = 0x14;
// 目標の適用は S0 に寄せ終わりの割合を返し、呼び元はそれを 0.5 と比べて分岐する。寄せ終わった時と同じ 1.0 を返す。
// 中身はケーブ（field_caves::CameraHold）に置き、関数の先頭の PUSH の次の 1 語だけをそこへの B にする。
// 切り替えが 1 語なので、どのスレッドから戻しても途中の状態を実行しない。R0 は呼び元が戻った直後に読み直す。
constexpr float Follow = 0.35f;            // 1 フレームで目標へ寄る割合

const auto cave = field_caves::CameraHold();
const CaveWords caves[] = {{field_caves::Address(4), cave}};
const PatchWord words[] = {{CameraHold0_addr, field_caves::Branch(CameraHold0_addr, g_TextPagePadding_addr + field_caves::kAllocations[4].offset, 0xEA000000u), CameraHold0_crc32}};
PatchSet patch(NativePatchMemory(), words, caves);
bool wired = false;

const void *owner_ = nullptr;
Target target_ = nullptr;
bool snap_ = false, following = false;
Lost lost = Lost::None;
std::uintptr_t camera_ = 0;
float offset[3]{}, current[3]{};

std::uintptr_t Camera() { return reinterpret_cast<std::uintptr_t>(*reinterpret_cast<vc_CAMERA1_t *>(vc_CAMERA1_addr)); }
bool InVillage() { return *reinterpret_cast<g_CurrentRoomId_t *>(g_CurrentRoomId_addr) == 0; }
bool IsHeap(std::uintptr_t p) { return memory::IsHeapPointer(p); }
void Stop() { if (following) patch.Set(false); following = false; }
void Lose(Lost why) { Stop(); lost = why; }
} // namespace

bool Wire() { wired = patch.Wire() == Result::Ok; return wired; }
void Shutdown() { Stop(); patch.Shutdown(); wired = false; owner_ = nullptr; }

bool Acquire(const void *owner, Target target, bool snap) {
    if (!wired || !target || (owner_ && owner_ != owner)) return false;
    owner_ = owner; target_ = target; snap_ = snap; lost = Lost::None;
    return true;
}
void Release(const void *owner) {
    if (owner_ != owner) return;
    Stop();
    owner_ = nullptr; target_ = nullptr;
}
bool Available() {
    return wired && InVillage() && IsHeap(Camera()) && IsHeap(reinterpret_cast<std::uintptr_t>(player::LocalActor()));
}
bool Following() { return following; }
Lost LostReason() { return lost; }

void Step() {
    if (!owner_ || !target_) return;
    if (!following) {
        if (lost != Lost::None) return;
        if (!InVillage()) { Lose(Lost::LeftVillage); return; }
        const auto camera = Camera();
        const auto player = reinterpret_cast<std::uintptr_t>(player::LocalActor());
        if (!IsHeap(camera) || !IsHeap(player)) { Lose(Lost::NoCamera); return; }
        // 基準位置とプレイヤーのずれは高さだけ控える。横と奥行きのずれまで引き継ぐと、歩いた直後の遅れの分だけ
        // カーソルが画面の中央から偏る。落ち着いたカメラと同じく、目標を基準位置に置く。
        const auto *base = reinterpret_cast<const float *>(camera + CameraBase);
        const auto *pos = reinterpret_cast<const float *>(player + PlayerPosition);
        for (unsigned i = 0; i < 3; ++i) { offset[i] = i == 1 ? base[i] - pos[i] : 0.0f; current[i] = base[i]; }
        if (snap_) {
            float at[3];
            target_(at);
            for (unsigned i = 0; i < 3; ++i) current[i] = at[i] + offset[i];
            snap_ = false;
        }
        if (patch.Set(true) != Result::Ok) { Lose(Lost::Foreign); return; } // ほかの改造が当たっている
        camera_ = camera;
        following = true;
        return;
    }
    if (!InVillage() || Camera() != camera_) { Lose(Lost::LeftVillage); return; }
    float at[3];
    target_(at);
    auto *base = reinterpret_cast<float *>(camera_ + CameraBase);
    for (unsigned i = 0; i < 3; ++i) {
        current[i] += (at[i] + offset[i] - current[i]) * Follow;
        base[i] = current[i];
    }
}
} // namespace gohan::game::field_camera
