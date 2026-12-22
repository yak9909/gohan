#include "game/player_look.hpp"
#include "game/memory.hpp"
#include "game/look_sync.hpp"
#include "game/player_banks.hpp"
#include "game/player_face.hpp"

namespace gohan::game::style {
namespace {
int Within(int value, int count) { return value < count ? value : -1; }
} // namespace

bool ReadLook(Choice &look, bool &girl) {
    const auto *save = player::LocalActor() ? player_banks::OwnSave() : nullptr;
    if (!save) return false;
    const auto &r = save->look;
    look = {Within(r.face, tables::EyeShapes), Within(r.eye_color, tables::EyeColors), Within(r.tan / 2, tables::Skins), ScreenHair(r.hair_style),
            Within(r.hair_color, tables::HairColors)};
    girl = !player_banks::IsBoy(*save);
    return true;
}
bool ApplyLook(const Choice &choice) {
    auto *actor = player::LocalActor();
    auto *save = actor ? player_banks::OwnSave() : nullptr;
    if (!save) return false;
    auto &r = save->look;
    if (choice.hair >= 0) r.hair_style = std::uint8_t(GameHair(choice.hair));
    if (choice.hair_color >= 0) r.hair_color = std::uint8_t(choice.hair_color);
    const bool eye_shape = choice.eye_shape >= 0 && choice.eye_shape != r.face;
    if (eye_shape) {
        r.face = std::uint8_t(choice.eye_shape);
        player_face::Reload();
    }
    if (choice.eye_color >= 0) r.eye_color = std::uint8_t(choice.eye_color);
    // 画面の肌は日焼けの 2 段ずつ。同じ肌のままなら、端数を落とさないよう書かない。
    if (choice.skin >= 0 && choice.skin != r.tan / 2 && memory::Readable(reinterpret_cast<std::uintptr_t>(&player_banks::Model(actor)), sizeof(generated::PlayerModel))) {
        r.tan = std::uint8_t(choice.skin * 2);
        player_banks::Model(actor).tan = choice.skin; // 体を作る時にしか読み直されないので、直にも書く
    }
    reinterpret_cast<generated::vc_UPDATE_t>(generated::vc_UPDATE_addr)(actor);
    look_sync::Request(eye_shape);
    return true;
}
} // namespace gohan::game::style
