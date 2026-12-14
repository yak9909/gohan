#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"

namespace gohan::game::sound {
namespace {
using namespace generated;
// 音の管理役（symbols に名前が無い大域変数）。音程つきの鳴らし方は +0xC5C が真・+0xC5D が偽・+0xCB8 が 2 の時だけ鳴る。
constexpr std::uintptr_t SoundManager = 0x00947080;
constexpr float PanScale = 0.00625f; // 引数 = 世界 x × 0.00625（ゲームの移動の音と同じ）
}
void Play(std::uint32_t id) {
    reinterpret_cast<Game_PlaySound_t>(Game_PlaySound_addr)(static_cast<AcnlCatalogSoundId_F015>(id));
}
void PlayPitched(std::uint32_t id, float world_x) {
    const auto mgr = *reinterpret_cast<const std::uintptr_t *>(SoundManager);
    if (mgr && memory::Readable(mgr + 0xC5C, 0x60)) {
        const auto *p = reinterpret_cast<const std::uint8_t *>(mgr);
        if (p[0xC5C] && !p[0xC5D] && *reinterpret_cast<const std::uint32_t *>(mgr + 0xCB8) == 2) {
            reinterpret_cast<Game_PlaySePanRepeatVaried_t>(Game_PlaySePanRepeatVaried_addr)(int(id), world_x * PanScale);
            return;
        }
    }
    Play(id);
}
} // namespace gohan::game::sound
