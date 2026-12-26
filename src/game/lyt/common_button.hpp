#pragma once
#include "game/lyt/group_anim.hpp"
#include <string>

// ゲームの共通のボタン（つやのある縞のボタン）。部品も、出入り・触れた時・決めた時の動きも、ゲームの物をそのまま使う。
namespace gohan::game::lyt {
class CommonButton {
  public:
    static constexpr const char *ArcPath = "Layout/common/cmn_btn.arc";
    static constexpr float Left = -99, Right = 99, Bottom = -103; // ゲームが 2 つ並べる時の場所（画面の中心から）
    static constexpr int Width = 116, Height = 28;                // 触れる大きさ
    // primary: 選ばれている色（橙）。でなければ水色。
    bool Build(Arc &arc, const char *text, float x, float y, bool primary, std::uint8_t priority);
    bool Ready() const { return layout_.Ready(); }
    void SetText(const char *text);
    // ほかのレイアウトの場所に付けて、そこの一部として出す（ゲームの確認の窓と同じ形）。出したままになり、Commit は要らない。
    bool Attach(generated::NwLytPane *to);
    void Show(bool shown);
    void SetEnabled(bool enabled);
    void SetPressed(bool pressed);
    void Decide(); // 決めた動き
    bool Deciding() const { return touch_ok_.Bound() || select_ok_.Bound(); }
    void Step();
    bool Hidden() const { return !shown_ && !out_.Bound(); }
    void Commit() { if (!Hidden()) layout_.Commit(1); else layout_.Detach(); }
    void Detach() { layout_.Detach(); }
    void Reset(); // Arc より先に
  private:
    void Look();
    void Pose(GroupAnim &anim, float frame); // そのコマの形にして、動きは外す
    ArcLayout layout_;
    GroupAnim in_, out_, ng_, select_, select_ok_, touch_, touch_ok_;
    std::string text_;
    bool primary_ = false, enabled_ = true, pressed_ = false, shown_ = false, attached_ = false;
};
} // namespace gohan::game::lyt
