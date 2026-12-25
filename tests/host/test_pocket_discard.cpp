// 持ち物から「どれを捨てる？」の画面へ移り、選んで戻るまでの段取り。
#include "game/pocket_discard_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::pocket_discard;

namespace {
// 選ぶ画面が出て、結果を待つ所まで進める
Flow Opened() {
    Flow f;
    f.Start();
    Seen s;
    s.asked = s.screen = true;
    for (int i = 0; i < 20; ++i) assert(f.Step(s) == Do::None); // 持ち物の画面が閉じるまで
    s.asked = s.screen = false;
    assert(f.Step(s) == Do::Restore); // 命令が読まれたら、書き替えはすぐ戻す
    for (int i = 0; i < 30; ++i) assert(f.Step(s) == Do::None); // 読み込み
    s.screen = true; // 画面はできたが、結果の欄はまだ前の値
    s.chosen = true;
    assert(f.Step(s) == Do::None && f.Now() == Phase::Opening);
    s.chosen = false; s.deciding = true;
    assert(f.Step(s) == Do::None && f.Now() == Phase::Choosing);
    for (int i = 0; i < 5000; ++i) assert(f.Step(s) == Do::None); // いくらでも考えてよい
    return f;
}
} // namespace

int main() {
    Flow off;
    assert(off.Step({}) == Do::None && off.Now() == Phase::Off);
    Seen s;
    { // 決定 → 戻ってから捨てる
        auto f = Opened();
        s = {}; s.screen = s.chosen = true;
        assert(f.Step(s) == Do::Take && f.Now() == Phase::Returning);
        s.screen = false;
        for (int i = 0; i < 60; ++i) assert(f.Step(s) == Do::None);
        s.screen = s.pocket = true;
        assert(f.Step(s) == Do::Throw && f.Now() == Phase::Off && f.Step(s) == Do::None);
    }
    { // 取消 → 戻るだけ
        auto f = Opened();
        s = {}; s.screen = true;
        assert(f.Step(s) == Do::Return);
        s.pocket = true;
        assert(f.Step(s) == Do::Quit && f.Now() == Phase::Off);
    }
    { // メニューごと閉じた → 戻さず、捨てない
        auto f = Opened();
        s = {}; s.screen = s.leaving = true;
        assert(f.Step(s) == Do::Quit && f.Now() == Phase::Off);
    }
    { // 命令が読まれない・画面が来ない・戻って来ない時は、あきらめる
        Flow f;
        f.Start();
        s = {}; s.asked = true;
        unsigned n = 0;
        while (f.Step(s) == Do::None) assert(++n < 1000);
        assert(f.Now() == Phase::Off);
        f.Start();
        s = {};
        assert(f.Step(s) == Do::Restore);
        for (n = 0; f.Step(s) == Do::None;) assert(++n < 1000);
        assert(f.Now() == Phase::Off);
        f = Opened();
        s.screen = s.chosen = true;
        assert(f.Step(s) == Do::Take);
        for (n = 0; f.Step(s) == Do::None;) assert(++n < 1000);
        assert(f.Now() == Phase::Off);
    }
    std::puts("pocket_discard OK");
}
