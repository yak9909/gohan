#include "game/lyt/common_button.hpp"
#include "core/utf.hpp"
#include <iterator>

namespace gohan::game::lyt {
namespace {
constexpr const char *Colours = "G_btn", *Whole = "G_inout"; // ゲームの、色と形の組・出入りの組
constexpr unsigned Commands = 0x1400, TextRoom = 24; // TextRoom: 文の長さの上限（字）
}
bool CommonButton::Build(Arc &arc, const char *text, float x, float y, bool primary, std::uint8_t priority) {
    if (!layout_.Build(arc, "cmn_btn.bclyt", Commands, priority)) return false;
    struct { GroupAnim *anim; const char *name; } const anims[] = {
        {&in_, "cmn_btn_in.bclan"}, {&out_, "cmn_btn_out.bclan"}, {&ng_, "cmn_btn_ng.bclan"}, {&select_, "cmn_btn_select.bclan"},
        {&select_ok_, "cmn_btn_select_ok.bclan"}, {&touch_, "cmn_btn_touch.bclan"}, {&touch_ok_, "cmn_btn_touch_ok.bclan"}};
    for (const auto &a : anims) if (!a.anim->Load(arc, a.name)) return false;
    auto *all = layout_.Find("N_all");
    if (!all || !layout_.Find("T_btn") || !layout_.Find("S_btn")) return false;
    SetPosition(all, x, y);
    SetVisible(all, false);
    for (const char *wide : {"T_btn_W", "S_btn_W"}) SetVisible(layout_.Find(wide), false); // 長い文の時の字
    // ゲームの部品の文字欄は、文字を入れる領域が 0。確保しないと、入れた文字は捨てられる。
    for (const char *name : {"T_btn", "S_btn"}) {
        auto *box = reinterpret_cast<generated::NwLytTextBox *>(layout_.Find(name));
        reinterpret_cast<generated::nwlyt_TextBox_AllocStringBuffer_0_t>(generated::nwlyt_TextBox_AllocStringBuffer_0_addr)(box, TextRoom, box->batch ? box->batch->flags : 0);
    }
    primary_ = primary;
    enabled_ = true;
    pressed_ = shown_ = false;
    SetText(text);
    Look();
    return true;
}
void CommonButton::SetText(const char *text) {
    if (!Ready() || text_ == text) return;
    text_ = text;
    char16_t wide[TextRoom];
    const auto n = core::ToUtf16(text_, wide, std::size(wide)).written;
    for (const char *name : {"T_btn", "S_btn"})
        reinterpret_cast<generated::nwlyt_TextBox_SetString_t>(generated::nwlyt_TextBox_SetString_addr)(
            reinterpret_cast<generated::NwLytTextBox *>(layout_.Find(name)), reinterpret_cast<const std::uint16_t *>(wide), 0, unsigned(n));
}
void CommonButton::Pose(GroupAnim &anim, float frame) {
    anim.Bind(layout_, Colours, frame);
    anim.Apply();
    anim.Unbind();
}
void CommonButton::Look() {
    Pose(ng_, enabled_ ? 1.0f : 0.0f);
    if (enabled_) Pose(select_, primary_ ? 1.0f : 0.0f);
}
bool CommonButton::Attach(generated::NwLytPane *to) {
    auto *root = Ready() ? layout_.Node()->root : nullptr;
    if (!root || !to || root->parent) return false;
    reinterpret_cast<generated::nwlyt_Pane_AppendChild_t>(generated::nwlyt_Pane_AppendChild_addr)(int(reinterpret_cast<std::uintptr_t>(to)), int(reinterpret_cast<std::uintptr_t>(root)));
    attached_ = shown_ = true;
    in_.Bind(layout_, Whole, in_.Last()); // 出入りは、付けた先の動きに任せる
    in_.Apply();
    in_.Unbind();
    return true;
}
void CommonButton::Show(bool shown) {
    if (!Ready() || shown_ == shown) return;
    shown_ = shown;
    auto &next = shown ? in_ : out_;
    (shown ? out_ : in_).Unbind();
    next.Bind(layout_, Whole);
}
void CommonButton::SetEnabled(bool enabled) {
    if (!Ready() || enabled_ == enabled) return;
    enabled_ = enabled;
    Look();
}
void CommonButton::SetPressed(bool pressed) {
    if (!Ready() || pressed_ == pressed) return;
    pressed_ = pressed;
    if (!touch_ok_.Bound()) Pose(touch_, pressed ? 1.0f : 0.0f);
}
void CommonButton::Decide() {
    if (!Ready() || !enabled_) return;
    pressed_ = false;
    touch_ok_.Bind(layout_, Colours);
    if (primary_) select_ok_.Bind(layout_, Colours);
}
void CommonButton::Step() {
    if (!Ready()) return;
    for (auto *anim : {&in_, &out_, &touch_ok_, &select_ok_}) {
        if (!anim->Bound()) continue;
        const bool moving = anim->Step();
        if (attached_) anim->Apply(); // 自分では載せないので、値をここで書く
        if (moving) continue;
        anim->Unbind(); // 値は残る
        if (anim == &select_ok_) Look();
    }
}
void CommonButton::Reset() {
    if (attached_) {
        auto *root = layout_.Node()->root;
        reinterpret_cast<generated::nwlyt_Pane_RemoveChild_t>(generated::nwlyt_Pane_RemoveChild_addr)(int(reinterpret_cast<std::uintptr_t>(root->parent)), int(reinterpret_cast<std::uintptr_t>(root)));
    }
    attached_ = false;
    for (auto *anim : {&in_, &out_, &ng_, &select_, &select_ok_, &touch_, &touch_ok_}) anim->Reset();
    layout_.Reset();
    text_.clear();
    shown_ = pressed_ = false;
}
} // namespace gohan::game::lyt
