// メニューの画面の読み込みを、そのフレームのうちに待つ決まり。
#include "game/menu_load_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gohan::game::menu_load;

int main() {
    std::uint32_t now = 1000;
    int calls = 0, ready_at = 6;
    const auto clock = [&] { return now; };
    const auto nap = [&] { ++now; };
    const auto create = [&] { return ++calls >= ready_at ? 2 : 3; };
    // 段が 6 つある画面は、1 度の呼び出しで終わる
    WaitBudget budget;
    assert(Hurry(budget, create, clock, nap) == 2 && calls == 6 && now == 1005);
    // 初めからできている・失敗した画面は、待たずに 1 回だけ
    calls = 0; ready_at = 1;
    assert(Hurry(budget, create, clock, nap) == 2 && calls == 1);
    calls = 0;
    assert(Hurry(budget, [&] { ++calls; return 1; }, clock, nap) == 1 && calls == 1);
    // 終わらない画面: 上限まで待ってあきらめ、次のフレームからは 1 回ずつ
    WaitBudget stuck;
    const auto never = [&] { ++calls; return 3; };
    now = 5000; calls = 0;
    assert(Hurry(stuck, never, clock, nap) == 3 && now - 5000 == WaitBudget::Most);
    const auto after = now;
    for (int i = 0; i < 50; ++i) { calls = 0; assert(Hurry(stuck, never, clock, nap) == 3 && calls == 1); }
    assert(now == after);
    now = 5000 + WaitBudget::Window; // 時間がたてば、また待てる
    calls = 0;
    assert(Hurry(stuck, never, clock, nap) == 3 && calls > 1);
    // 1 回の組み立てが長い時も、上限を超えたら止まる。時計が止まっていても終わる
    WaitBudget slow;
    calls = 0; now = 9000;
    assert(Hurry(slow, [&] { ++calls; now += 100; return 3; }, clock, nap) == 3 && calls <= 5);
    WaitBudget frozen;
    calls = 0;
    assert(Hurry(frozen, never, [] { return 7u; }, [] {}) == 3 && calls == int(WaitBudget::Most) + 1);
    std::puts("menu_load OK");
}
