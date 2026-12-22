// スタイル変更の画面: 髪の番号・触れた的・髪のページの送り・押した時の動き。
#include "features/hhd_style/rules.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::features::hhd_style;
namespace style = gohan::game::style;

int main() {
    // 髪の番号は往復し、寝癖（16・33）は画面に無い。
    for (int i = 0; i < style::HairStyles; ++i) assert(style::ScreenHair(style::GameHair(i)) == i);
    assert(style::GameHair(15) == 15 && style::GameHair(16) == 17 && style::GameHair(31) == 32);
    for (int bad : {-1, 16, 33, 34}) assert(style::ScreenHair(bad) == -1);

    assert((Hit(4, 14, false) == Target{Target::EyeShape, 0}) && (Hit(315, 139, false) == Target{Target::EyeShape, 11}));
    assert((Hit(65, 149, false) == Target{Target::EyeColor, 0}) && (Hit(286, 202, false) == Target{Target::Skin, 7}));
    assert((Hit(65, 177, true) == Target{Target::HairColor, 8}) && Hit(4, 14, true).kind == Target::None);
    for (bool hair : {false, true}) assert(Hit(7, 209, hair).kind == Target::Mode && Hit(312, 236, hair).kind == Target::Decide);

    HairPager p;
    p.Reset(2);
    assert(p.Page() == 2 && p.Offset() == 0 && (p.Hit(25, 8) == Target{Target::Hair, 16}) && (p.Hit(294, 142) == Target{Target::Hair, 23}));
    assert(p.Hit(0, 50).kind == Target::PreviousPage && p.Hit(319, 50).kind == Target::NextPage);
    // L/R は隣のページへちょうど着く。端では動かない。
    std::uint32_t now = 1000;
    p.RequestStep(1, now);
    for (int i = 0; i < 60; ++i) p.Idle(now += 33);
    assert(p.Page() == 3 && p.Offset() == 0);
    p.RequestStep(1, now);
    p.Idle(now += 33);
    assert(p.Scroll() == HairPager::Width * 3);
    // 滑っている最中に触れたら、止めるだけ。
    p.RequestStep(-1, now);
    p.Idle(now += 33);
    const float stopped = p.Scroll();
    assert(stopped < HairPager::Width * 3 && p.Press(60, 40, now).kind == Target::None);
    p.Release(now += 33);
    p.Idle(now += 33);
    assert(p.Scroll() == stopped);
    // 指で引くと、押し始めの的は外れ、ページへは吸い付かない。
    p.Reset(1);
    auto target = p.Press(200, 40, now += 100);
    assert((target == Target{Target::Hair, 12}));
    assert(p.Hold(202, 40, now += 33, target));
    bool on = true;
    for (int x = 195; x > 80; x -= 8) on = p.Hold(x, 40, now += 33, target);
    assert(!on && p.Scroll() > HairPager::Width && p.Offset() != 0);
    for (int i = 0; i < 12; ++i) p.Hold(83, 40, now += 33, target); // 止めてから離す
    p.Release(now += 33);
    const float rest = p.Scroll();
    p.Idle(now += 33);
    assert(p.Scroll() == rest);

    // 触れている間の L/R は覚えておき、離してから今の位置を元に滑る（押し続けた時間で飛ばない）。
    p.Reset(1);
    p.Press(200, 40, now += 100);
    p.RequestStep(1, now);
    now += 1000;
    p.Release(now);
    p.Idle(now);
    assert(p.Scroll() == HairPager::Width);
    p.Idle(now += 33);
    assert(p.Scroll() > HairPager::Width && p.Scroll() < HairPager::Width * 1.5f);
    for (int i = 0; i < 60; ++i) p.Idle(now += 33);
    assert(p.Scroll() == HairPager::Width * 2);

    // 顔の画面・メニューの間は止まり、戻った時は止まった所から続く（止まっていた時間で飛ばない）。
    p.Reset(1);
    p.RequestStep(1, now);
    p.Idle(now += 33);
    const float paused = p.Scroll();
    for (int i = 0; i < 60; ++i) p.Pause(now += 33);
    assert(p.Scroll() == paused);
    p.Idle(now += 33);
    assert(p.Scroll() > paused && p.Scroll() < HairPager::Width * 2);
    p.Reset(1);
    target = p.Press(200, 40, now += 100);
    for (int x = 192; x > 80; x -= 8) p.Hold(x, 40, now += 16, target);
    p.Release(now += 16); // 投げる
    p.Idle(now += 16);
    const float thrown = p.Scroll();
    for (int i = 0; i < 60; ++i) p.Pause(now += 16);
    assert(p.Scroll() == thrown);
    p.Idle(now += 16);
    assert(p.Scroll() > thrown && p.Scroll() < thrown + 41);

    // 複製は、倒し切って 1 秒に 240 度。遊びの中と、間が空いた時は回らない。
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    assert(near(Turned(0, 1, 100), 24) && near(Turned(0, -1, 100), 336) && near(Turned(350, 2, 100), 14) && near(Turned(0, 0.5f, 100), 12));
    assert(Turned(5, 0.1f, 100) == 5 && Turned(5, 1, 500) == 5);

    // 押した形から始まり、元の形で終わる。
    using namespace tables;
    for (const auto *press : {&CellPress, &SwatchPress, &ButtonPress})
        for (unsigned i = 0; i < press->count; ++i) {
            const auto &t = press->tracks[i];
            assert(Evaluate(t.decide, t.count, 0) == t.touched);
            const float last = Evaluate(t.decide, t.count, press->frames);
            assert(last == (t.target == Track::Y || t.target == Track::Turn ? 0.0f : 1.0f));
        }
    std::puts("hhd_style: ok");
}
