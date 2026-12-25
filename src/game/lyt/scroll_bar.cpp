#include "game/lyt/scroll_bar.hpp"
#include <cstring>

namespace gohan::game::lyt {
namespace {
constexpr const char *Bar = "G_bar_00", *Knob = "G_btn_00", *Up = "G_triT_00", *Down = "G_triB_00"; // ゲームの、溝・つまみ・矢印の組
constexpr unsigned Commands = 0x2000;
constexpr float LongKind = 0;                // 長さの種類（一番長い物）
constexpr float Shrink = 0.7f, Stretch = 1.2f; // 全体の縮みと、溝だけの伸び
void Scale(generated::NwLytPane *pane, float x, float y) {
    pane->scale[0] = x;
    pane->scale[1] = y;
    pane->flags &= std::uint8_t(~0x30u); // 行列を作り直させる
}
}
bool ScrollBar::Build(Arc &arc, std::uint8_t priority) {
    if (!layout_.Build(arc, "scrl_bar.bclyt", Commands, priority)) return false;
    struct { GroupAnim *anim; const char *name; } const anims[] = {
        {&kind_, "scrl_bar_kind.bclan"}, {&ng_, "scrl_bar_ng.bclan"}, {&select_, "scrl_bar_select.bclan"}, {&touch_, "scrl_bar_touch.bclan"}};
    for (const auto &a : anims) if (!a.anim->Load(arc, a.name)) return false;
    for (const char *name : {"N_All", "N_btn_00", "N_bar_00", "N_triT_00", "N_triB_00"}) if (!layout_.Find(name)) return false;
    for (const char *group : {Bar, Up, Down}) Pose(kind_, group, LongKind);
    Scale(layout_.Find("N_All"), Shrink, Shrink);
    Scale(layout_.Find("N_bar_00"), 1, Stretch);
    SetPosition(layout_.Find("N_triT_00"), 0, float(ScrollKnob::Arrow) / Shrink);
    SetPosition(layout_.Find("N_triB_00"), 0, -float(ScrollKnob::Arrow) / Shrink);
    set_ = false;
    pressed_ = Part::None;
    return true;
}
bool ScrollBar::BuildArrows(Arc &arc, std::uint8_t priority, float distance) {
    if (!Build(arc, priority)) return false;
    for (const char *name : {"N_btn_00", "N_bar_00"}) SetVisible(layout_.Find(name), false);
    SetPosition(layout_.Find("N_triT_00"), 0, distance);
    SetPosition(layout_.Find("N_triB_00"), 0, -distance);
    layout_.Find("N_All")->rotate[2] = 90; // 上の矢印が左へ、下の矢印が右へ来る
    Scale(layout_.Find("N_All"), 1, 1);    // 矢印は等倍
    for (const char *name : {"P_shT_00", "P_shB_00"}) SetPosition(layout_.Find(name), -2, 0); // 影は、回した後も下へ落とす
    up_ = down_ = true;
    Look();
    return true;
}
bool ScrollBar::BuildWide(Arc &arc, std::uint8_t priority, float half) {
    constexpr float ToArrow = 13, LongHalf = 72; // 溝の端から矢印の中心まで。一番長い種類の、溝の半分
    if (!BuildArrows(arc, priority, half + ToArrow)) return false;
    for (const char *name : {"N_btn_00", "N_bar_00"}) SetVisible(layout_.Find(name), true);
    Scale(layout_.Find("N_bar_00"), 1, 1);
    // 溝の絵は端が 0 で、長さの分だけ続く。伸ばした分も同じ割合で広げると、端の形が変わらない。
    for (const char *name : {"P_barT_00", "P_barB_00"}) {
        auto *picture = reinterpret_cast<generated::NwLytPicture *>(layout_.Find(name));
        if (!picture || !picture->tex_coords) return false;
        SetSize(&picture->pane, picture->pane.width, half);
        float uv[4][2];
        std::memcpy(uv, picture->tex_coords[0].coordinates, sizeof(uv));
        for (auto &corner : uv) corner[1] *= half / LongHalf;
        SetUv(picture, 0, uv);
    }
    return true;
}
void ScrollBar::SetKnob(float place) {
    if (Ready()) SetPosition(layout_.Find("N_btn_00"), 0, place);
}
void ScrollBar::Pose(GroupAnim &anim, const char *group, float frame) {
    anim.Bind(layout_, group, frame);
    anim.Apply();
    anim.Unbind();
}
void ScrollBar::Look() {
    Pose(select_, Knob, pressed_ == Part::Knob ? 1.0f : 0.0f);
    struct { const char *group; Part part; bool enabled; } const arrows[] = {{Up, Part::Up, up_}, {Down, Part::Down, down_}};
    for (const auto &a : arrows) {
        const float down = a.enabled && pressed_ == a.part ? 1.0f : 0.0f;
        Pose(touch_, a.group, down);
        Pose(select_, a.group, down);
        if (!a.enabled) Pose(ng_, a.group, 0);
    }
}
void ScrollBar::Place(float x, float y) {
    if (Ready()) SetPosition(layout_.Find("N_All"), x, y);
}
void ScrollBar::Set(ScrollKnob knob, float row) {
    if (!Ready() || (set_ && knob == knob_ && row == row_)) return;
    const bool resized = !set_ || !(knob == knob_), up = row > 0, down = row < float(knob.Last());
    const bool changed = !set_ || up != up_ || down != down_;
    knob_ = knob;
    row_ = row;
    up_ = up;
    down_ = down;
    set_ = true;
    if (resized) SetVisible(layout_.Find("N_All"), knob.Shown());
    SetPosition(layout_.Find("N_btn_00"), 0, knob.Centre(row) / Shrink);
    if (changed) Look();
}
void ScrollBar::SetPressed(Part part) {
    if (!Ready() || pressed_ == part) return;
    pressed_ = part;
    Look();
}
void ScrollBar::Reset() {
    for (auto *anim : {&kind_, &ng_, &select_, &touch_}) anim->Reset();
    layout_.Reset();
    set_ = false;
    pressed_ = Part::None;
}
} // namespace gohan::game::lyt
