#pragma once
#include <cmath>
#include <cstdint>

// ラジアルメニューの選び方。ゲームに触れない（PC で試験する）。
namespace gohan::features::radial {
inline constexpr float Tilt = .45f;    // これより倒したら、その向きを選ぶ
inline constexpr float Sticky = 8;     // 境目で行ったり来たりしないように、今選んでいる物を広く取る角度
inline constexpr unsigned TapFrames = 15; // これより短く押して離したら、出したままにする

// (x, y) は倒した向き（-1〜1、上が正）。番号は上から時計回り。倒していなければ −1。
inline int Pick(float x, float y, int count, int now) {
    if (count < 1 || x * x + y * y < Tilt * Tilt) return -1;
    const float slice = 360.0f / float(count);
    const float angle = std::atan2(x, y) * 57.29578f; // 上が 0、右回りが正
    const auto from = [&](int i) { return std::fabs(std::remainder(angle - slice * float(i), 360.0f)); };
    if (now >= 0 && now < count && from(now) <= slice / 2 + Sticky) return now;
    int best = 0;
    for (int i = 1; i < count; ++i) if (from(i) < from(best)) best = i;
    return best;
}

// 出すのに押したボタン。走りながら（B）や、ほかのボタンを押したまま出しても、肩と十字だけを見る。
inline std::uint16_t Trigger(std::uint16_t held, std::uint16_t face) { return held & ~face ? std::uint16_t(held & ~face) : held; }

struct Pad {
    float x = 0, y = 0;
    std::uint16_t buttons = 0;
};
enum class Event { None, Moved, Decided, Closed };
// 押しながら倒して離すと決まる。短く押して離した時は出したままで、A で決め、B で閉じる。
class Session {
  public:
    // trigger: 出すのに押したボタン（押したまま）。メニューから出した時は 0。
    void Begin(std::uint16_t trigger, std::uint16_t held) { *this = {}; trigger_ = trigger; previous_ = held; }
    int Selected() const { return selected_; }
    bool Holding() const { return trigger_ != 0; }
    void Pause(std::uint16_t buttons) { trigger_ = 0; previous_ = buttons; } // gohan のメニューを操作している間
    Event Step(const Pad &pad, int count, std::uint16_t decide, std::uint16_t cancel) {
        const auto pressed = std::uint16_t(pad.buttons & ~previous_);
        previous_ = pad.buttons;
        ++frames_;
        if (pressed & cancel) return Event::Closed;
        const int tilted = Pick(pad.x, pad.y, count, selected_);
        if (tilted < 0) armed_ = true;
        const int next = armed_ ? tilted : -1; // 歩きながら出した時は、一度戻すまで選ばない
        if (trigger_ && (pad.buttons & trigger_) != trigger_) { // 離した
            trigger_ = 0;
            if (selected_ >= 0) return Event::Decided; // 離す時に戻りかけた指で、選んだ物が外れないように、前のフレームの物を使う
            if (frames_ > TapFrames) return Event::Closed;
        }
        if ((pressed & decide) && selected_ >= 0) return Event::Decided;
        if (next == selected_ || (next < 0 && !trigger_)) return Event::None; // 出したままの間は、指を戻しても選んだまま
        selected_ = next;
        return next >= 0 ? Event::Moved : Event::None;
    }

  private:
    std::uint16_t trigger_ = 0, previous_ = 0;
    unsigned frames_ = 0;
    int selected_ = -1;
    bool armed_ = false;
};
} // namespace gohan::features::radial
