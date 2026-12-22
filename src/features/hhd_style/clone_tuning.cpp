#include "features/hhd_style/clone_tuning.hpp"
#ifdef GOHAN_DEV
#include "game/player_clone.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include <string>

namespace gohan::features::hhd_style::clone_tuning {
namespace {
namespace clone = game::player_clone;
using menu::s32;
bool shown = false;
clone::Settings settings{.look = {}, .pose = {.yaw = 0, .pitch = 10, .x = 330, .y = 150, .zoom = 0.6f}};

menu::Result Show(bool on) {
    if (on == shown) return menu::Result::Ok;
    // スタイル変更の画面が使っている間と、前の体を片付けている間は出せない。
    if (on && clone::Now().wanted) return menu::Result::Busy;
    shown = on;
    if (!on) clone::Hide();
    else {
        clone::Set(settings);
        clone::Show();
        if (!clone::Now().wanted) { shown = false; return menu::Result::Unsupported; }
    }
    return menu::Result::Ok;
}
bool IsShown() { return shown; }
menu::Result Status() {
    constexpr const char *stages[] = {"なし", "作成中", "表示中", "片付け中", "作れない"};
    const auto now = clone::Now();
    menu::PostText("複製の状態", (std::string(stages[now.stage]) + (now.stage == 2 && !clone::Ready() ? "（カメラ待ち）" : "")).c_str());
    return menu::Result::Ok;
}
// 値を受け取り、行き先へ入れて反映する。
template <class Write> consteval menu::SettingValue Value(Write) {
    return {.applied = [](s32 value) { Write{}(value); if (shown) clone::Set(settings); }};
}
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::DevCloneShow, menu::Patch{.set = Show, .is_active = IsShown}),
    GOHAN_ITEM(menu::MenuId::DevCloneHair, Value([](s32 v) { settings.look.hair = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneHairColor, Value([](s32 v) { settings.look.hair_color = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneYaw, Value([](s32 v) { settings.pose.yaw = float(v); })),
    GOHAN_ITEM(menu::MenuId::DevClonePitch, Value([](s32 v) { settings.pose.pitch = float(v); })),
    GOHAN_ITEM(menu::MenuId::DevCloneX, Value([](s32 v) { settings.pose.x = float(v); })),
    GOHAN_ITEM(menu::MenuId::DevCloneY, Value([](s32 v) { settings.pose.y = float(v); })),
    GOHAN_ITEM(menu::MenuId::DevCloneZoom, Value([](s32 v) { settings.pose.zoom = float(v) / 100; })),
    GOHAN_ITEM(menu::MenuId::DevCloneBrightness, Value([](s32 v) { settings.light.brightness = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneLightX, Value([](s32 v) { settings.light.x = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneLightY, Value([](s32 v) { settings.light.y = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneLightZ, Value([](s32 v) { settings.light.z = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneAmbient, Value([](s32 v) { settings.light.ambient = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneLightAmbient, Value([](s32 v) { settings.light.light_ambient = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneDiffuse, Value([](s32 v) { settings.light.diffuse = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneSpecular, Value([](s32 v) { settings.light.specular = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneSky, Value([](s32 v) { settings.light.sky = v; })),
    GOHAN_ITEM(menu::MenuId::DevCloneStatus, menu::Trigger{.run = Status}),
};
} // namespace
void Step() {
    if (!shown) return;
    const auto now = clone::Now();
    if (now.wanted && !now.failed) return;
    // 部屋が変わった・作れなかった。項目も OFF に戻す。
    menu::PostText("複製", now.failed ? "複製を作れません" : "部屋が変わったので消しました", now.failed);
    clone::Hide();
    shown = false;
}
void Yield() { shown = false; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::hhd_style::clone_tuning
#endif
