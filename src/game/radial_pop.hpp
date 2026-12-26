#pragma once
#include <algorithm>

// ラジアルメニューの出入り。ボタンは、それぞれの中心から、少しずつ遅れて広がる。消える時は一緒に縮む。PC で試験する。
namespace gohan::game::radial_board {
class Pop {
  public:
    static constexpr int Slots = 4, Frames = 5, Delay = 2; // 1 つが広がる長さ / 次のボタンまでの遅れ（フレーム）
    void Begin() { *this = {}; }
    void Step(bool shown) {
        if (shown && clock_ < Delay * Slots) ++clock_;
        const auto move = [&](int &at, bool started) { at = std::clamp(at + (!shown ? -1 : started ? 1 : 0), 0, Frames); };
        move(whole_, true);
        for (int i = 0; i < Slots; ++i) move(slots_[i], clock_ > Delay * i);
    }
    float Slot(int i) const { return Ease(slots_[i]); } // 上から時計回り。0 = 出ていない、1 = 出切った
    float Whole() const { return Ease(whole_); }        // 後ろの影とクロスヘアー
    bool Gone() const { return !whole_ && std::all_of(slots_, slots_ + Slots, [](int at) { return !at; }); }

  private:
    static float Ease(int at) {
        const float away = 1 - float(at) / Frames;
        return 1 - away * away;
    }
    int clock_ = 0, whole_ = 0, slots_[Slots]{};
};
} // namespace gohan::game::radial_board
