#include "menu/pointer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace gohan::menu::desktop {
float AccelerationFactor(float v) {
    if (v < kSlowMmPerSecond) // 遅い: 0 で最小、しきい値で 1 になる直線
        return kSlowestFactor + (1.0f - kSlowestFactor) * v / kSlowMmPerSecond;
    if (v < kFastMmPerSecond) return 1.0f;
    // 速い: libinput と同じ形の曲線 1 + k (v/t)(v - t)。しきい値の 4 倍で最大にし、それ以上は増やさない。
    const float t = kFastMmPerSecond, upper = t * 4.0f;
    const float k = (kFastestFactor - 1.0f) / (4.0f * (upper - t));
    const float s = std::min(v, upper);
    return 1.0f + k * (s / t) * (s - t);
}

void Pointer::Reset(int x, int y) {
    x_ = static_cast<float>(std::clamp(x, 0, kScreenWidth - 1));
    y_ = static_cast<float>(std::clamp(y, 0, kScreenHeight - 1));
    touching_ = false;
    moved_ = 0;
    r_prev_ = l_prev_ = false;
    tapped_ = touch_held_ = false;
    sliding_ = false;
    slide_speed_ = 0;
    pressed_ = false;
    press_ = {};
    grab_ = {};
}

void Pointer::Warp(int x, int y) {
    x_ = static_cast<float>(std::clamp(x, 0, kScreenWidth - 1));
    y_ = static_cast<float>(std::clamp(y, 0, kScreenHeight - 1));
}

void Pointer::Press(Desktop &desktop) {
    edges_.down = true;
    if (overlay_) { // メニューの上: 窓には作用しない
        pressed_ = true;
        press_ = {};
        return;
    }
    const Hit hit = desktop.HitTest(X(), Y());
    if (hit.id)
        desktop.Front(hit.id); // 前に出すクリックは、中身にもそのまま作用する
    // 押した物（項目・ボタン）を覚える。中身の空いた所（物が無い）は題と同じくつかんで動かす。
    const u32 target = Resolve(hit);
    const bool empty = hit.part == Part::Content && target == 0;
    if (hit.part == Part::Title || hit.part == Part::Edge || empty) {
        const Window *w = desktop.Find(hit.id);
        grab_ = {hit.id, empty ? Part::Title : hit.part, hit.edges, w ? w->rect : Rect{}, X(), Y()};
        return;
    }
    pressed_ = true;
    press_ = hit;
    press_target_ = target;
}

u32 Pointer::Resolve(const Hit &hit) const {
    // 答える者が無ければ、窓の中身は全体で 1 つの物（空きは無い）。
    return target_of_ ? target_of_(target_context_, hit, X(), Y()) : 1;
}

unsigned Pointer::Release(Desktop &desktop, PointerEvent *out) {
    if (grab_.id || pressed_) edges_.up = true; // 音のための離した印（クリックにならなくても鳴らす）
    if (grab_.id) { // 移動・大きさ変更の確定。クリックは出さない
        grab_ = {};
        return 0;
    }
    if (!pressed_)
        return 0;
    pressed_ = false;
    if (overlay_) {
        out[0] = {EventKind::Click, Hit{}, X(), Y()};
        return 1;
    }
    // クリックは、押した物と同じ物の上で離した時だけ。窓・部分・中の物（項目・ボタン）まで同じであること。
    // 押している間に中身が変わった（戻る・スクロール・別の項目へ動いた）なら、離した所の物は押した物と違う。
    const Hit hit = desktop.HitTest(X(), Y());
    if (hit.id != press_.id || hit.part != press_.part || Resolve(hit) != press_target_)
        return 0;
    if (hit.part == Part::Close) {
        out[0] = {EventKind::Close, hit, X(), Y()};
        return 1;
    }
    out[0] = {EventKind::Click, hit, X(), Y()};
    return 1;
}

unsigned Pointer::Step(const PointerInput &input, Desktop &desktop, PointerEvent *out) {
    unsigned n = 0;
    edges_ = {};
    // 1. 下画面の接触: 置いた所は基準にするだけ。続く差分だけカーソルを動かす。
    if (input.touching && !touching_) {
        touching_ = true;
        edges_.touch = true;
        last_x_ = input.touch_x;
        last_y_ = input.touch_y;
        moved_ = 0;
        touch_start_ = input.now;
        center_x_ = static_cast<float>(input.touch_x);
        center_y_ = static_cast<float>(input.touch_y);
        velocity_ = 0;
        last_now_ = input.now;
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
        // 揺れの幅の円の中なら動かさない。越えたら、円の縁が指に届くまで中心を引き寄せ、その分だけ動かす。
        const float fx = static_cast<float>(input.touch_x) - center_x_, fy = static_cast<float>(input.touch_y) - center_y_;
        const float distance = std::sqrt(fx * fx + fy * fy);
        float mx = 0, my = 0;
        if (distance > kJitterPixels) {
            const float pull = (distance - kJitterPixels) / distance;
            mx = fx * pull;
            my = fy * pull;
            center_x_ += mx;
            center_y_ += my;
        }
        // 速さ（mm/s）で倍率を決める。前のフレームの速さとの間をシンプソンの公式でならす（libinput と同じ）。
        const u32 elapsed = std::max<u32>(1, input.now - last_now_);
        last_now_ = input.now;
        const float speed = std::sqrt(mx * mx + my * my) / kPixelsPerMm * 1000.0f / static_cast<float>(elapsed);
        const float factor = (AccelerationFactor(velocity_) + 4.0f * AccelerationFactor((velocity_ + speed) / 2.0f) +
                              AccelerationFactor(speed)) / 6.0f;
        velocity_ = speed;
        x_ = std::clamp(x_ + mx * kCursorGain * factor, 0.0f, static_cast<float>(kScreenWidth - 1));
        y_ = std::clamp(y_ + my * kCursorGain * factor, 0.0f, static_cast<float>(kScreenHeight - 1));
    } else if (touching_) {
        touching_ = false;
        if (touch_held_) {
            // ダブルタップの 2 回目の指を離した: つかみ・押下を終えるだけで、クリックにはしない
            // （1 回目のタップで開いたフォルダの中の物を、勢いで開かない。2026-12-10 利用者の指示）。
            touch_held_ = false;
            if (!input.r) {
                if (grab_.id || pressed_) edges_.up = true;
                grab_ = {};
                pressed_ = false;
            }
        } else {
            // タップ＝R の押して離す。R を押している間・押下中・つかみ中は作らない（二重の決定を防ぐ）。
            const bool tap = input.now - touch_start_ <= kTapMilliseconds && moved_ <= kTapSlop &&
                             !input.r && !pressed_ && !grab_.id;
            if (tap) {
                edges_.tap = true;
                Press(desktop);
                n += Release(desktop, out + n);
                tapped_ = true;
                last_tap_ = input.now;
            }
        }
    }
    // 1b. スライドパッド: 遊びの外の傾きの 2 乗に比例した速さで動かす（指と同時でも足す）。
    {
        const float mag = std::sqrt(input.slide_x * input.slide_x + input.slide_y * input.slide_y);
        if (mag > kSlideDeadZone) {
            const u32 elapsed = sliding_ ? std::min<u32>(100, input.now - slide_now_) : 0;
            const float t = std::min(1.0f, (mag - kSlideDeadZone) / (1.0f - kSlideDeadZone));
            const float pixels = kSlidePixelsPerSecond * t * t * static_cast<float>(elapsed) / 1000.0f;
            x_ = std::clamp(x_ + input.slide_x / mag * pixels, 0.0f, static_cast<float>(kScreenWidth - 1));
            y_ = std::clamp(y_ - input.slide_y / mag * pixels, 0.0f, static_cast<float>(kScreenHeight - 1));
            slide_speed_ = kSlidePixelsPerSecond * t * t / (kCursorGain * kPixelsPerMm);
            sliding_ = true;
        } else {
            slide_speed_ = 0;
            sliding_ = false;
        }
        slide_now_ = input.now;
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
    if (input.l != l_prev_) (input.l ? edges_.down : edges_.up) = true; // 右ボタンも押す・離すの音
    if (input.l && !l_prev_ && n < kMaxEvents) {
        const Hit hit = overlay_ ? Hit{} : desktop.HitTest(X(), Y());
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
    // 右クリックのメニューが出ている間は、裏の窓（端・中身）に乗った表示にしない。
    if (overlay_)
        return {};
    return desktop.HitTest(X(), Y());
}
} // namespace gohan::menu::desktop
