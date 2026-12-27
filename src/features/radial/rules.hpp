#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// ラジアルメニューの選び方。ゲームに触れない（PC で試験する）。
// 長さは、丸の真ん中からボタンの中心までを 1 とする。
namespace gohan::features::radial {
inline constexpr float Reach = 1.1f;   // 倒し切った時に、クロスヘアーが届く所
inline constexpr float Touch = .62f;   // ボタンの中心からこの中に入ったら、合わせた事にする（絵のふちの少し外まで）
inline constexpr float Keep = .72f;    // 合わせたボタンは、少し広く取る（境目で行ったり来たりしない）
inline constexpr float Neutral = .3f;  // これより倒していなければ、戻したと見る
inline constexpr unsigned TapFrames = 15; // これより短く押して離したら、出したままにする

struct Point {
    float x = 0, y = 0; // 上が正
};
// スライドパッド（-1〜1）から、クロスヘアーの場所へ。
inline Point Aim(float x, float y) {
    const float length = std::sqrt(x * x + y * y), scale = length > 1 ? Reach / length : Reach;
    return {x * scale, y * scale};
}
// クロスヘアーが乗っているボタン。番号は上から時計回り。無ければ −1。
inline int Pick(Point at, int count, int now) {
    const auto from = [&](int i) {
        const float angle = 6.2831853f * float(i) / float(count), dx = at.x - std::sin(angle), dy = at.y - std::cos(angle);
        return std::sqrt(dx * dx + dy * dy);
    };
    if (now >= 0 && now < count && from(now) <= Keep) return now;
    int best = -1;
    for (int i = 0; i < count; ++i) if (from(i) <= Touch && (best < 0 || from(i) < from(best))) best = i;
    return best;
}
// 出すのに押したボタン。走りながら（B）や、ほかのボタンを押したまま出しても、肩と十字だけを見る。
inline std::uint16_t Trigger(std::uint16_t held, std::uint16_t face) { return held & ~face ? std::uint16_t(held & ~face) : held; }

struct Pad {
    float x = 0, y = 0;
    std::uint16_t buttons = 0;
};
enum class Event { None, Moved, Decided, Closed };
// 押したまま合わせて離すと決まる。短く押して離した時は出したままで、合わせて A で決め、B で閉じる。
class Session {
  public:
    // trigger: 出すのに押したボタン（押したまま）。メニューから出した時は 0。
    void Begin(std::uint16_t trigger, std::uint16_t held) { *this = {}; trigger_ = trigger; previous_ = held; }
    int Selected() const { return selected_; }
    Point Cursor() const { return cursor_; }
    bool Holding() const { return trigger_ != 0; }
    void Pause(std::uint16_t buttons) { trigger_ = 0; previous_ = buttons; } // gohan のメニューを操作している間
    Event Step(const Pad &pad, int count, std::uint16_t decide, std::uint16_t cancel) {
        const auto pressed = std::uint16_t(pad.buttons & ~previous_);
        previous_ = pad.buttons;
        ++frames_;
        if (pressed & cancel) return Event::Closed;
        if (trigger_ && (pad.buttons & trigger_) != trigger_) { // 離した
            trigger_ = 0;
            // 歩きながら短く押した時は、倒していた向きのボタンを開かずに、出したままにする。
            if (selected_ >= 0 && (steered_ || frames_ > TapFrames)) return Event::Decided; // 離すのと同時に指が戻っても外れないように、前のフレームの物を使う
            if (frames_ > TapFrames) return Event::Closed;
        }
        if ((pressed & decide) && selected_ >= 0) return Event::Decided;
        if (pad.x * pad.x + pad.y * pad.y < Neutral * Neutral) steered_ = true;
        cursor_ = Aim(pad.x, pad.y);
        const int next = Pick(cursor_, count, selected_);
        if (next == selected_) return Event::None;
        if (selected_ >= 0) steered_ = true;
        selected_ = next;
        return next >= 0 ? Event::Moved : Event::None;
    }

  private:
    std::uint16_t trigger_ = 0, previous_ = 0;
    unsigned frames_ = 0;
    int selected_ = -1;
    Point cursor_;
    bool steered_ = false; // 出してから、スライドパッドを戻したか、別のボタンへ動かした
};
} // namespace gohan::features::radial
