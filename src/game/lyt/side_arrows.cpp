#include "game/lyt/side_arrows.hpp"
#include "game/heap.hpp"

namespace gohan::game::lyt {
void SideArrows::Step(bool shown, float x, float y, int pressed, float distance, std::uint8_t priority) {
    if (!shown) {
        bar_.Detach();
        // 読み込みの途中では返さない。読み込み係が書く先を残す。
        if (loading_ && !(loading_ = !arc_.LoadStep(ScrollBar::ArcPath))) idle_ = 0;
        if (loading_ || !held_ || ++idle_ < RetireFrames) return;
        bar_.Reset();
        arc_.Reset();
        held_ = failed_ = false;
        return;
    }
    idle_ = 0;
    if (failed_) return; // 組めなかった画面では、もう試さない
    if (!bar_.Ready()) {
        if (!held_ && !heap::LayoutRoom()) return; // 入場の時だけ足りないことがある。次のフレームでまた見る
        held_ = true;
        loading_ = !arc_.LoadStep(ScrollBar::ArcPath);
        if (loading_) return;
        if (!bar_.BuildArrows(arc_, priority, distance)) {
            bar_.Reset();
            failed_ = true;
            return;
        }
    }
    bar_.Place(x, y);
    bar_.SetPressed(pressed < 0 ? ScrollBar::Part::Up : pressed > 0 ? ScrollBar::Part::Down : ScrollBar::Part::None);
    bar_.Commit();
}
} // namespace gohan::game::lyt
