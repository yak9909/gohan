#pragma once
#include "game/lyt/group_anim.hpp"
#include "game/lyt/scroll_knob.hpp"

// ゲームの共通のスクロールバー。部品と、押した時・動かせない時の色と形はゲームの物。細い場所に置くため、縮めて溝を伸ばす。
namespace gohan::game::lyt {
class ScrollBar {
  public:
    static constexpr const char *ArcPath = "Layout/common/scrl_bar.arc";
    enum class Part { None, Up, Down, Knob };
    bool Build(Arc &arc, std::uint8_t priority);
    // 矢印だけを、左（Up）と右（Down）に向けて組む。distance は中心から矢印の中心まで。Set は使わない。
    bool BuildArrows(Arc &arc, std::uint8_t priority, float distance);
    // 横向きの、等倍の棒。左が Up、右が Down。half は溝の半分の長さ。Set の代わりに SetKnob を使う。
    bool BuildWide(Arc &arc, std::uint8_t priority, float half);
    void SetKnob(float place); // つまみの中心（棒の中心から、左が正）
    bool Ready() const { return layout_.Ready(); }
    void Place(float x, float y);             // バーの中心
    void Set(ScrollKnob knob, float row);     // row は小数でもよい（つまみを動かしている間）
    void SetPressed(Part part);
    void Commit() { layout_.Commit(1); }
    void Detach() { layout_.Detach(); }
    void Reset(); // Arc より先に
  private:
    void Pose(GroupAnim &anim, const char *group, float frame);
    void Look();
    ArcLayout layout_;
    GroupAnim kind_, ng_, select_, touch_;
    ScrollKnob knob_;
    float row_ = 0;
    bool up_ = false, down_ = false, set_ = false;
    Part pressed_ = Part::None;
};
} // namespace gohan::game::lyt
