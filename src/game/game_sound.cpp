#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include <cstddef>

namespace gohan::game::sound {
namespace {
using namespace generated;
// 音程つきの鳴らし方は、音の管理役の +0xC5C が真・+0xC5D が偽・+0xCB8 が 2 の時だけ鳴る。
static_assert(offsetof(SoundMgr, ready) == 0xC5C && offsetof(SoundMgr, suspended) == 0xC5D);
SoundMgr *suspended_manager = nullptr; // 止めている間だけ
std::uint8_t suspended_before = 0;
SoundMgr *Manager() { return *reinterpret_cast<g_SoundMgr_t *>(g_SoundMgr_addr); }
constexpr float PanScale = 0.00625f; // 引数 = 世界 x × 0.00625（ゲームの移動の音と同じ）
}
void Play(std::uint32_t id) {
    reinterpret_cast<Game_PlaySound_t>(Game_PlaySound_addr)(static_cast<AcnlCatalogSoundId_F015>(id));
}
void PlayPitched(std::uint32_t id, float world_x) {
    const auto mgr = reinterpret_cast<std::uintptr_t>(Manager());
    if (mgr && memory::Readable(mgr + 0xC5C, 0x60)) {
        const auto *p = reinterpret_cast<const std::uint8_t *>(mgr);
        if (p[0xC5C] && !p[0xC5D] && *reinterpret_cast<const std::uint32_t *>(mgr + 0xCB8) == 2) {
            reinterpret_cast<Game_PlaySePanRepeatVaried_t>(Game_PlaySePanRepeatVaried_addr)(int(id), world_x * PanScale);
            return;
        }
    }
    Play(id);
}
void Suspend(bool on) {
    auto *manager = Manager();
    if (on && !suspended_manager && memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(manager))) {
        suspended_manager = manager;
        suspended_before = manager->suspended;
        manager->suspended = 1;
    } else if (!on && suspended_manager) {
        if (manager == suspended_manager) manager->suspended = suspended_before;
        suspended_manager = nullptr;
    }
}
} // namespace gohan::game::sound
