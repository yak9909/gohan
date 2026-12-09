#include "menu/pointer.hpp"
#include <algorithm>
#include <cstdlib>

namespace gohan::menu::desktop {
void Pointer::Reset(int x, int y) {
    x_ = static_cast<float>(std::clamp(x, 0, kScreenWidth - 1));
    y_ = static_cast<float>(std::clamp(y, 0, kScreenHeight - 1));
    touching_ = false;
    moved_ = 0;
    r_prev_ = l_prev_ = false;
    tapped_ = touch_held_ = false;
    pressed_ = false;
    press_ = {};
    grab_ = {};
}

void Pointer::Warp(int x, int y) {
    x_ = static_cast<float>(std::clamp(x, 0, kScreenWidth - 1));
    y_ = static_cast<float>(std::clamp(y, 0, kScreenHeight - 1));
}

void Pointer::Press(Desktop &desktop) {
    const Hit hit = desktop.HitTest(X(), Y());
    if (hit.id)
        desktop.Front(hit.id); // 前に出すクリックは、中身にもそのまま作用する
    if (hit.part == Part::Title || hit.part == Part::Edge) {
        const Window *w = desktop.Find(hit.id);
        grab_ = {hit.id, hit.part, hit.edges, w ? w->rect : Rect{}, X(), Y()};
        return;
    }
    pressed_ = true;
    press_ = hit;
}

unsigned Pointer::Release(Desktop &desktop, PointerEvent *out) {
    if (grab_.id) { // 移動・大きさ変更の確定。クリックは出さない
        grab_ = {};
        return 0;
    }
    if (!pressed_)
        return 0;
    pressed_ = false;
    const Hit hit = desktop.HitTest(X(), Y());
    if (hit.id != press_.id || hit.part != press_.part)
        return 0; // 押した所と違う所で離したら何もしない
    if (hit.part == Part::Close) {
        out[0] = {EventKind::Close, hit, X(), Y()};
        return 1;
    }
    out[0] = {EventKind::Click, hit, X(), Y()};
    return 1;
}

unsigned Pointer::Step(const PointerInput &input, Desktop &desktop, PointerEvent *out) {
    unsigned n = 0;
    // 1. 下画面の接触: 置いた所は基準にするだけ。続く差分だけカーソルを動かす。
    if (input.touching && !touching_) {
        touching_ = true;
        last_x_ = input.touch_x;
        last_y_ = input.touch_y;
        moved_ = 0;
        touch_start_ = input.now;
        // タップの直後に置いた指は、左ボタンを押したままと同じ（つかむ・ドラッグ）。R の間は作らない。
        if (tapped_ && input.now - last_tap_ <= kDoubleTapMilliseconds && !input.r && !pressed_ && !grab_.id) {
            touch_held_ = true;
            Press(desktop);
        }
        tapped_ = false;
    } else if (input.touching) {
        const int dx = input.touch_x - last_x_, dy = input.touch_y - last_y_;
        last_x_ = input.touch_x;
        last_y_ = input.touch_y;
        moved_ += std::abs(dx) + std::abs(dy);
        x_ = std::clamp(x_ + static_cast<float>(dx) * kCursorGain, 0.0f, static_cast<float>(kScreenWidth - 1));
        y_ = std::clamp(y_ + static_cast<float>(dy) * kCursorGain, 0.0f, static_cast<float>(kScreenHeight - 1));
    } else if (touching_) {
        touching_ = false;
        if (touch_held_) {
            // ダブルタップ長押しの指を離した: R を離したのと同じ（短ければダブルクリックの 2 回目になる）。
            touch_held_ = false;
            if (!input.r) n += Release(desktop, out + n);
        } else {
            // タップ＝R の押して離す。R を押している間・押下中・つかみ中は作らない（二重の決定を防ぐ）。
            const bool tap = input.now - touch_start_ <= kTapMilliseconds && moved_ <= kTapSlop &&
                             !input.r && !pressed_ && !grab_.id;
            if (tap) {
                Press(desktop);
                n += Release(desktop, out + n);
                tapped_ = true;
                last_tap_ = input.now;
            }
        }
    }
    // 2. つかんでいる窓を、つかんだ時からのカーソルの移動量で動かす（指を離しても R の間は続く）。
    if (grab_.id) {
        const int dx = X() - grab_.cursor_x, dy = Y() - grab_.cursor_y;
        if (grab_.part == Part::Title)
            desktop.MoveTo(grab_.id, grab_.start.x + dx, grab_.start.y + dy);
        else
            desktop.Resize(grab_.id, grab_.start, grab_.edges, dx, dy);
        if (!desktop.Find(grab_.id))
            grab_ = {};
    }
    // 3. R（左ボタン）
    if (input.r && !r_prev_)
        Press(desktop);
    else if (!input.r && r_prev_ && n < kMaxEvents)
        n += Release(desktop, out + n);
    r_prev_ = input.r;
    // 4. L（右ボタン）: 押した瞬間の対象で右クリック。
    if (input.l && !l_prev_ && n < kMaxEvents) {
        const Hit hit = desktop.HitTest(X(), Y());
        if (hit.id)
            desktop.Front(hit.id);
        out[n++] = {EventKind::RightClick, hit, X(), Y()};
    }
    l_prev_ = input.l;
    return n;
}

Hit Pointer::Hover(const Desktop &desktop) const {
    if (grab_.id)
        return {grab_.id, grab_.part, grab_.edges};
    return desktop.HitTest(X(), Y());
}
} // namespace gohan::menu::desktop
