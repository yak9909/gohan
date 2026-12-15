// 持ち物の選択肢を増やす: 足す行の並び・空き枠・ローン返済（旧版の振る舞いを期待値に）。
#include "game/inventory_options_rules.hpp"
#include <cassert>
#include <cstdio>
using namespace gohan::game::inventory_options;

int main() {
    Kind k[KindCount];
    // 普通の品: 複製 → ラッピング → 収納する。返済はベル袋だけ。
    assert(PlanRows(3, 6, 0xF, false, k) == 3 && k[0] == Duplicate && k[1] == Wrap && k[2] == Store);
    // ベル袋: 返済が先頭。
    assert(PlanRows(2, 6, 0xF, true, k) == 4 && k[0] == RepayLoan && k[1] == Duplicate && k[2] == Wrap && k[3] == Store);
    // 6 行に収まる分だけ。元の行で埋まる品には足さない。
    assert(PlanRows(5, 6, 0xF, true, k) == 1 && k[0] == RepayLoan);
    assert(PlanRows(6, 6, 0xF, false, k) == 0);
    // 窓の行の数が 6 より少なければ、その数まで。7 以上でも 6 まで。
    assert(PlanRows(2, 3, 0xF, false, k) == 1 && k[0] == Duplicate);
    assert(PlanRows(2, 9, 0xF, false, k) == 3);
    // 選んだ行だけ。たべる・じめんにおく（bit4・5）は行を足さない。
    assert(PlanRows(2, 6, 0x30, false, k) == 0);
    assert(PlanRows(2, 6, 0x4, false, k) == 1 && k[0] == Store);
    assert(PlanRows(2, 6, 0x8, false, k) == 0);

    // 生の空き枠: 下位 15 ビットが 0x7FFE（旗のビット 15 は見ない）。
    const std::uint32_t slots[4] = {0x2001, 0x00007FFF, 0x0000FFFE, 0x7FFE};
    assert(FindRawEmpty(slots, 4) == 2);
    assert(FindRawEmpty(slots, 2) == -1);
    assert(IsEmptyItem(0x7FFE) && !IsEmptyItem(0x7FFD));

    // ローン返済。
    auto r = RepayWithBag(30000, 100000, 500);
    assert(r.result == RepayResult::Done && r.debt == 70000 && r.bank == 500);
    r = RepayWithBag(30000, 10000, 500);
    assert(r.result == RepayResult::Done && r.debt == 0 && r.bank == 20500);
    // 余りが貯金に入りきらない時は何も変えない。
    r = RepayWithBag(30000, 10000, BankLimit - 19999);
    assert(r.result == RepayResult::BankFull && r.debt == 10000 && r.bank == BankLimit - 19999);
    r = RepayWithBag(30000, 10000, BankLimit - 20000);
    assert(r.result == RepayResult::Done && r.bank == BankLimit);
    // ローンが無い・袋が空・貯金の値が壊れている時は何もしない。
    assert(RepayWithBag(30000, 0, 0).result == RepayResult::Invalid);
    assert(RepayWithBag(0, 100, 0).result == RepayResult::Invalid);
    assert(RepayWithBag(100, 100, -1).result == RepayResult::Invalid);
    assert(RepayWithBag(100, 100, BankLimit + 1).result == RepayResult::Invalid);
    std::puts("inventory options: ok");
    return 0;
}
