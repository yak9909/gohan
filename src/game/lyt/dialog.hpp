#pragma once
#include "game/lyt/common_button.hpp"

// ゲームの確認の窓（後ろを暗くして、文とボタン 2 つを出す）。窓の部品・動き・音・ボタンの場所と割り当ては、ゲームの物をそのまま使う。
// ゲームの窓は文を番号でしか受け取らないので、画面としては開かず、部品だけを借りて、好きな文を入れる。
namespace gohan::game::lyt {
class Dialog {
  public:
    enum class Button : std::uint8_t { None, No, Yes }; // No: 左で B。Yes: 右で A
    static constexpr unsigned Commands = 0x4C00;        // ゲームが窓に取る量
    static constexpr int NoX = 100, YesX = 220, ButtonY = 186; // ボタンの中心（下画面の画素）
    static constexpr Button HitTest(int x, int y) {
        const int dy = y - ButtonY + CommonButton::Height / 2;
        if (dy < 0 || dy >= CommonButton::Height) return Button::None;
        const auto on = [x](int centre) { const int dx = x - centre + CommonButton::Width / 2; return dx >= 0 && dx < CommonButton::Width; };
        return on(NoX) ? Button::No : on(YesX) ? Button::Yes : Button::None;
    }
    bool LoadStep() { return arc_.LoadStep("Layout/common/cmn_dialog_A.arc"); }
    bool Build(Arc &buttons, std::uint8_t priority); // LoadStep と、共通のボタンの資源が済んでから
    void Open(const char *text, const char *no, const char *yes); // text は 3 行まで（\n で区切る）
    bool Busy() const { return stage_ != Stage::Closed; }
    bool Waiting() const { return stage_ == Stage::Wait; } // ボタンを受け付けている
    void SetPressed(Button button);
    void Decide(Button button);
    // 答え。ゲームと同じく、窓が消えてから渡す。受け取ったら消える。
    Button TakeAnswer() { const auto a = Busy() ? Button::None : answer_; if (a != Button::None) answer_ = Button::None; return a; }
    void Dismiss(); // 答えなしで消す
    void Step();
    void Commit() { if (Busy()) layout_.Commit(1); else layout_.Detach(); }
    void Detach() { layout_.Detach(); }
    void Reset();

  private:
    enum class Stage : std::uint8_t { Closed, In, Wait, Decided, Out };
    void Leave(GroupAnim &anim);
    Arc arc_;
    ArcLayout layout_;
    CommonButton no_, yes_;
    GroupAnim in_, out_ok_, out_ng_;
    Stage stage_ = Stage::Closed;
    Button answer_ = Button::None;
};
} // namespace gohan::game::lyt
