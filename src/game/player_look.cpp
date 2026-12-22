#include "game/player_look.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"

namespace gohan::game::style {
namespace {
using namespace generated;
// プレイヤーのセーブの中: 見た目の 5 バイトと、性別（1 = 女の子）。
constexpr unsigned SaveLook = 4, SaveSex = 21946;
struct Record { std::uint8_t hair, hair_color, face, eye_color, tan; };
// プレイヤーの実体の中: 体のモデルが持つ日焼けの段階。体を作る時にしか読み直されないので、直にも書く。
constexpr unsigned ActorTan = 436 + 448;

// 通信番号で引いたセーブ。よその村へ来ている時は、ヒープでなく固定の領域にある。
std::uint8_t *Save() {
    const unsigned index = player::LocalIndex();
    if (index > 3) return nullptr;
    auto *save = reinterpret_cast<Save_GetPlayerByOnlineSlot_t>(Save_GetPlayerByOnlineSlot_addr)(index);
    return memory::Readable(reinterpret_cast<std::uintptr_t>(save), SaveSex + 1) ? reinterpret_cast<std::uint8_t *>(save) : nullptr;
}
int Within(int value, int count) { return value < count ? value : -1; }
} // namespace

bool ReadLook(Choice &look, bool &girl) {
    const auto *save = player::LocalActor() ? Save() : nullptr;
    if (!save) return false;
    const auto &r = *reinterpret_cast<const Record *>(save + SaveLook);
    look = {Within(r.face, tables::EyeShapes), Within(r.eye_color, tables::EyeColors), Within(r.tan / 2, tables::Skins), ScreenHair(r.hair),
            Within(r.hair_color, tables::HairColors)};
    girl = (save[SaveSex] & 1u) != 0;
    return true;
}
bool ApplyLook(const Choice &choice) {
    auto *actor = static_cast<std::uint8_t *>(player::LocalActor());
    auto *save = actor ? Save() : nullptr;
    if (!save) return false;
    auto &r = *reinterpret_cast<Record *>(save + SaveLook);
    if (choice.hair >= 0) r.hair = std::uint8_t(GameHair(choice.hair));
    if (choice.hair_color >= 0) r.hair_color = std::uint8_t(choice.hair_color);
    if (choice.eye_shape >= 0) r.face = std::uint8_t(choice.eye_shape);
    if (choice.eye_color >= 0) r.eye_color = std::uint8_t(choice.eye_color);
    // 画面の肌は日焼けの 2 段ずつ。同じ肌のままなら、端数を落とさないよう書かない。
    if (choice.skin >= 0 && choice.skin != r.tan / 2 && memory::Readable(reinterpret_cast<std::uintptr_t>(actor), ActorTan + 4)) {
        r.tan = std::uint8_t(choice.skin * 2);
        *reinterpret_cast<std::uint32_t *>(actor + ActorTan) = std::uint32_t(choice.skin);
    }
    reinterpret_cast<void (*)(void *)>(vc_UPDATE_addr)(actor);
    return true;
}
} // namespace gohan::game::style
