// 候補欄の並び・選択・タッチ（features/kanji/bar）。
#include "features/kanji/bar.hpp"
#include <cassert>
#include <cstdio>

using gohan::features::kanji::Bar;
namespace {
gohan::ui::input::Snapshot At(int x, int y = 58) { gohan::ui::input::Snapshot s; s.touching = true; s.x = x; s.y = y; return s; }
constexpr gohan::ui::input::Snapshot Up{};
Bar::Tap Tap(Bar &bar, int x, std::uint32_t &now, int y = 58, int shift = 0) {
    bar.Touch(At(x, y), shift, now += 16);
    bar.Touch(At(x, y), shift, now += 16);
    return bar.Touch(Up, shift, now += 16);
}
} // namespace
int main() {
    Bar bar;
    std::uint32_t now = 1000;
    bar.Move(1);
    assert(bar.Selected() < 0 && Tap(bar, 20, now) == Bar::Tap::None); // 候補が無い
    const float narrow[] = {32, 16, 48};
    bar.Set(narrow);
    assert(bar.At(1).x == 42 && bar.At(1).width == 24 && !bar.MoreLeft() && !bar.MoreRight());
    // 十字キー: 未選択から右で最初、左で最後。端では回る。
    bar.Move(1); assert(bar.Selected() == 0);
    bar.Move(-1); assert(bar.Selected() == 2);
    bar.Move(1); assert(bar.Selected() == 0);
    bar.Set(narrow); bar.Move(-1); assert(bar.Selected() == 2);
    // タップ: 1 回目は選ぶだけ、2 回目で決める。
    bar.Set(narrow);
    assert(Tap(bar, 50, now) == Bar::Tap::Focus && bar.Selected() == 1 && bar.Pulse(1, now) == 1 && bar.Pulse(1, now + 160) == 0);
    assert(Tap(bar, 50, now) == Bar::Tap::Confirm);
    assert(Tap(bar, 10, now) == Bar::Tap::Focus && bar.Selected() == 0);
    assert(Tap(bar, 200, now) == Bar::Tap::None && bar.Selected() == 0); // 候補の無い所
    // 欄の外で始めた指・キーボードが開く途中のずれ。
    assert(Tap(bar, 50, now, 80) == Bar::Tap::None && !bar.Capturing());
    assert(Tap(bar, 50, now, 58, 60) == Bar::Tap::None && Tap(bar, 50, now, 118, 60) == Bar::Tap::Focus);
    // 押している候補を光らせ、離すまで指を持つ。候補が入れ替わったら、その指では決めない。
    bar.Set(narrow);
    bar.Touch(At(50), 0, now += 16);
    assert(bar.Capturing() && bar.Lit(1) && !bar.Lit(0));
    bar.Set(narrow);
    assert(bar.Touch(Up, 0, now += 16) == Bar::Tap::None && bar.Selected() < 0 && !bar.Capturing());
    // 長い並び: 選ぶと見える所まで動く。指で動かしたら決めない。
    const float wide[] = {100, 100, 100, 100, 100};
    bar.Set(wide);
    assert(bar.MoreRight());
    bar.Move(-1);
    assert(bar.Selected() == 4 && bar.MoreLeft() && !bar.MoreRight() && bar.ScreenX(4) + bar.At(4).width == Bar::Right);
    bar.Move(1);
    assert(bar.ScreenX(0) == Bar::Left && !bar.MoreLeft());
    bar.Set(wide);
    bar.Touch(At(200), 0, now += 16);
    for (int x = 195; x >= 120; x -= 5) bar.Touch(At(x), 0, now += 16);
    assert(bar.ScreenX(0) < Bar::Left - 20 && bar.Touch(Up, 0, now += 16) == Bar::Tap::None && bar.Selected() < 0);
    const float thrown = bar.ScreenX(0);
    bar.Touch(Up, 0, now += 16);
    assert(bar.ScreenX(0) < thrown); // 慣性
    assert(Tap(bar, 100, now) == Bar::Tap::None && bar.Selected() < 0); // 動いている最中のタップは止めるだけ
    const float stopped = bar.ScreenX(0);
    bar.Touch(Up, 0, now += 16);
    assert(bar.ScreenX(0) == stopped);
    // メニューが開いた時: 離すまで、その指を新しい押下とみなさない。
    bar.Touch(At(50), 0, now += 16);
    bar.CancelTouch(true);
    bar.Touch(At(50), 0, now += 16);
    assert(!bar.Capturing() && bar.Touch(Up, 0, now += 16) == Bar::Tap::None);
    std::puts("kanji bar: OK");
}
