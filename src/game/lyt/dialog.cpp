#include "game/lyt/dialog.hpp"
#include "core/utf.hpp"
#include "game/game_sound.hpp"
#include <iterator>

namespace gohan::game::lyt {
namespace {
constexpr const char *Window = "G_dialog_A", *Shade = "G_black";
constexpr unsigned TextRoom = 80;
}
bool Dialog::Build(Arc &buttons, std::uint8_t priority) {
    if (!layout_.Build(arc_, "cmn_dialog_A.bclyt", Commands, priority)) return false;
    if (!in_.Load(arc_, "cmn_dialog_A_in_00.bclan") || !out_ok_.Load(arc_, "cmn_dialog_A_out_ok_00.bclan") || !out_ng_.Load(arc_, "cmn_dialog_A_out_ng_00.bclan")) return false;
    auto *box = reinterpret_cast<generated::NwLytTextBox *>(layout_.Find("T_msg_00"));
    auto *left = layout_.Find("N_pos_L"), *right = layout_.Find("N_pos_R");
    if (!box || !left || !right) return false;
    reinterpret_cast<generated::nwlyt_TextBox_AllocStringBuffer_0_t>(generated::nwlyt_TextBox_AllocStringBuffer_0_addr)(box, TextRoom, box->batch ? box->batch->flags : 0);
    return no_.Build(buttons, "やめる", 0, 0, false, priority) && yes_.Build(buttons, "はい", 0, 0, true, priority) && no_.Attach(left) && yes_.Attach(right);
}
void Dialog::Open(const char *text, const char *no, const char *yes) {
    if (!layout_.Ready() || Busy()) return;
    char16_t wide[TextRoom];
    const auto n = core::ToUtf16(text, wide, std::size(wide)).written;
    reinterpret_cast<generated::nwlyt_TextBox_SetString_t>(generated::nwlyt_TextBox_SetString_addr)(
        reinterpret_cast<generated::NwLytTextBox *>(layout_.Find("T_msg_00")), reinterpret_cast<const std::uint16_t *>(wide), 0, unsigned(n));
    no_.SetText(no);
    yes_.SetText(yes);
    SetVisible(layout_.Find("N_anime_00"), true);
    in_.Bind(layout_, Window, 0, Shade);
    answer_ = Button::None;
    stage_ = Stage::In;
    sound::Play(sound::DialogOpen);
}
void Dialog::SetPressed(Button button) {
    no_.SetPressed(button == Button::No);
    yes_.SetPressed(button == Button::Yes);
}
void Dialog::Decide(Button button) {
    if (!Waiting() || button == Button::None) return;
    SetPressed(Button::None);
    (button == Button::Yes ? yes_ : no_).Decide();
    sound::Play(button == Button::Yes ? sound::Decide : sound::Cancel);
    answer_ = button;
    stage_ = Stage::Decided;
}
void Dialog::Leave(GroupAnim &anim) {
    in_.Unbind();
    anim.Bind(layout_, Window, 0, Shade);
    stage_ = Stage::Out;
}
void Dialog::Dismiss() {
    if (!Busy()) return;
    answer_ = Button::None;
    if (stage_ != Stage::Out) Leave(out_ok_);
}
void Dialog::Step() {
    if (!Busy()) return;
    no_.Step();
    yes_.Step();
    if (stage_ == Stage::In) {
        if (in_.Step()) return;
        in_.Unbind(); // 値は残る
        stage_ = Stage::Wait;
    } else if (stage_ == Stage::Decided) {
        if (!no_.Deciding() && !yes_.Deciding()) Leave(answer_ == Button::Yes ? out_ok_ : out_ng_); // 消え方は、ゲームと同じく答えで違う
    } else if (stage_ == Stage::Out) {
        auto &anim = out_ok_.Bound() ? out_ok_ : out_ng_;
        if (anim.Step()) return;
        anim.Unbind();
        stage_ = Stage::Closed;
    }
}
void Dialog::Reset() {
    for (auto *anim : {&in_, &out_ok_, &out_ng_}) anim->Reset();
    no_.Reset(); // 窓に付けた物を外してから、窓を壊す
    yes_.Reset();
    layout_.Reset();
    arc_.Reset();
    stage_ = Stage::Closed;
    answer_ = Button::None;
}
} // namespace gohan::game::lyt
