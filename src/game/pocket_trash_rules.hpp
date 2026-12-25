#pragma once

// 手紙のボタンの場所に出す物の切り替え: ゲームを呼ばない規則（PC で試験する）。
namespace gohan::game::pocket_trash {
enum class Page : unsigned { Letter, Trash, Count };
// 矢印 1 回分だけ送る。端まで行くと反対の端へ回る。
constexpr Page Turned(Page page, int way) {
    constexpr int Count = int(Page::Count);
    return Page((int(page) + way % Count + Count) % Count);
}
// 画面の端・矢印・手紙・矢印・キャラの枠の間を、どれも 4 画素にそろえる並び（矢印の絵は幅 16、手紙は 64）。
// そのために手紙のボタンを LetterShift だけ動かす。矢印は、手紙の絵の中心から左右へ ArrowDistance。
// ずれは、手紙の当たり（幅 64）の中心から測る。手紙の絵の中心はその 4 画素右。ゴミ箱の絵は、その当たりの中心より 6 画素右にある。
inline constexpr float LetterShift = -3, ArrowShift = 4, ArrowDistance = 44, TrashShift = ArrowShift - 6;
// 触れる所は、手紙のボタンの当たりと隣の部品に重ならない広さ。
inline constexpr float ArrowInner = 36.5f, ArrowOuter = 54, ArrowHalfHeight = 17;
// 当たりの中心からのずれ（画素）が当たる矢印。-1 = 左、1 = 右、0 = 外。
constexpr int HitArrow(float dx, float dy) {
    dx -= ArrowShift;
    const float far = dx < 0 ? -dx : dx, high = dy < 0 ? -dy : dy;
    if (high > ArrowHalfHeight || far < ArrowInner || far > ArrowOuter) return 0;
    return dx < 0 ? -1 : 1;
}
// 矢印の上で押して、同じ矢印の上で離したら決まる。
class ArrowPress {
  public:
    // 決まった矢印（-1・1）。usable でない間は受け付けず、押しかけも忘れる。
    int Step(bool usable, bool touching, int hit) {
        const bool first = touching && !touching_;
        touching_ = touching;
        if (!usable) { held_ = 0; over_ = false; return 0; }
        if (first) held_ = hit;
        if (touching) { over_ = held_ && hit == held_; return 0; }
        const int decided = over_ ? held_ : 0;
        held_ = 0;
        over_ = false;
        return decided;
    }
    int Pressed() const { return over_ ? held_ : 0; }
    bool Holds() const { return held_ != 0; } // 指を離すまで、ゲームへタッチを渡さない
  private:
    int held_ = 0;
    bool over_ = false, touching_ = false;
};
} // namespace gohan::game::pocket_trash
