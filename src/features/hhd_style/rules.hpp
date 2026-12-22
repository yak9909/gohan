#pragma once
#include "game/style.hpp"
#include "menu/touch_scroll.hpp"
#include <cmath>
#include <initializer_list>
#include <utility>

// スタイル変更の画面の、ゲームに触れない規則: 触れた的と、髪のページの送りと、複製の回り方。
namespace gohan::features::hhd_style {
namespace tables = game::style::tables;
using game::style::Target, game::style::HairPages;

// 髪のページの外の的。hair_mode: 髪の画面か、顔の画面か。
inline Target Hit(int x, int y, bool hair_mode) {
    using namespace tables;
    if (ModeButton.Has(x, y)) return {Target::Mode};
    if (DecideButton.Has(x, y)) return {Target::Decide};
    const auto find = [&](Target::Kind kind, unsigned count, Rect (*rect)(unsigned)) {
        for (unsigned i = 0; i < count; ++i) if (rect(i).Has(x, y)) return Target{kind, int(i)};
        return Target{};
    };
    if (hair_mode) return find(Target::HairColor, HairColors, HairColorRect);
    for (const auto hit : {find(Target::EyeShape, EyeShapes, EyeShapeRect), find(Target::EyeColor, EyeColors, EyeColorRect),
                           find(Target::Skin, Skins, SkinRect)})
        if (hit.kind) return hit;
    return {};
}

// スライドパッドの横 slide（-1〜1）で ms だけ回した後の向き（0〜360 度）。倒した量に比例し、倒し切って 1 秒に 240 度。
inline float Turned(float yaw, float slide, std::uint32_t ms) {
    constexpr float Speed = 240.0f, Dead = 16.0f / 156.0f;
    if (ms >= 500 || std::fabs(slide) < Dead) return yaw; // 間が空いた時は飛ばさない
    yaw += Speed * std::fmax(-1.0f, std::fmin(slide, 1.0f)) * float(ms) / 1000.0f;
    return yaw - 360.0f * std::floor(yaw / 360.0f);
}

// 髪のページ。指で引いた所で止まり（ページへは吸い付かない）、L/R と端のタップは隣のページへ滑る。
class HairPager {
  public:
    static constexpr float Width = game::style::PageWidth;
    void Reset(int page) {
        scroll_ = {};
        scroll_.max = Width * float(HairPages - 1);
        scroll_.scroll = Width * float(page);
        stepping_ = touching_ = false;
        pending_ = 0;
    }
    float Scroll() const { return scroll_.scroll; }
    int Page() const { // 中央に最も近いページ
        const int page = int(scroll_.scroll / Width + 0.5f);
        return page < 0 ? 0 : page >= HairPages ? HairPages - 1 : page;
    }
    float Offset() const { return Width * float(Page()) - scroll_.scroll; } // 中央の枠のずれ
    Target Hit(int x, int y) const {
        using namespace tables;
        if (PagePrevious.Has(x, y)) return {Target::PreviousPage};
        if (PageNext.Has(x, y)) return {Target::NextPage};
        for (int page = Page() - 1; page <= Page() + 1; ++page) {
            if (page < 0 || page >= HairPages) continue;
            const int shift = int(std::lround(Width * float(page) - scroll_.scroll));
            for (unsigned i = 0; i < HairCells; ++i)
                if (HairRect(i).Has(x - shift, y)) return {Target::Hair, page * int(HairCells) + int(i)};
        }
        return {};
    }
    bool Touching() const { return touching_; }
    // 触れ始め。動いている最中なら止めるだけで、的にしない。
    Target Press(int x, int y, std::uint32_t now) {
        const bool moving = scroll_.Press(float(x), now) || stepping_;
        stepping_ = false;
        touching_ = true;
        return moving ? Target{} : Hit(x, y);
    }
    // 触れている間。押し始めの的のままなら true。
    bool Hold(int x, int y, std::uint32_t now, Target pressed) {
        scroll_.Hold(float(x), now);
        return !scroll_.Scrolling() && Hit(x, y) == pressed;
    }
    void Release(std::uint32_t now) {
        scroll_.Release(now);
        touching_ = false;
    }
    void RequestStep(int direction, std::uint32_t now) { // 触れている間は覚えておき、離してから、離した所を元に滑る
        if (touching_) {
            pending_ = direction;
            return;
        }
        int next = Page() + direction;
        next = next < 0 ? 0 : next >= HairPages ? HairPages - 1 : next;
        scroll_.Stop();
        target_ = Width * float(next);
        stepping_ = target_ != scroll_.scroll;
        tick_ = now;
    }
    void Pause(std::uint32_t now) { // 動きを止めておく間、毎フレーム
        scroll_.Pause(now);
        tick_ = now;
    }
    void Idle(std::uint32_t now) { // 触れていない間、毎フレーム
        if (pending_) RequestStep(std::exchange(pending_, 0), now);
        if (!stepping_) return scroll_.Idle(now);
        const float frames = float(now - tick_) / 1000.0f * FrameRate;
        tick_ = now;
        const float distance = target_ - scroll_.scroll;
        const float least = LeastStep * frames, most = MostStep * frames;
        float step = distance * (1.0f - std::pow(1.0f - Approach, frames));
        if (std::fabs(step) < least) step = std::copysign(least, distance);
        else if (std::fabs(step) > most) step = std::copysign(most, step);
        if (std::fabs(step) >= std::fabs(distance)) {
            scroll_.scroll = target_;
            stepping_ = false;
        } else scroll_.scroll += step;
    }
  private:
    static constexpr float FrameRate = 30.0f, Approach = 0.2f, LeastStep = 0.5f, MostStep = 25.0f; // 1 フレームあたり
    menu::TouchScroll scroll_;
    bool stepping_ = false, touching_ = false;
    int pending_ = 0;
    float target_ = 0;
    std::uint32_t tick_ = 0;
};
} // namespace gohan::features::hhd_style
