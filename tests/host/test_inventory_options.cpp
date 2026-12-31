// 持ち物の選択肢を増やす: 足す行の並び・空き枠・ローン返済（旧版の振る舞いを期待値に）。
#include "game/inventory_options_rules.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace gohan::game::inventory_options;

int main() {
    Kind k[KindCount];
    // 普通の品: 複製 → ラッピング → 収納する。返済はベル袋だけ。
    const auto extra = [&](unsigned count, unsigned capacity, unsigned mask, bool bag) {
        const auto plan = PlanRows(count, capacity, mask, bag, k);
        assert(plan.kept == count); // 指定が無ければ、元の行は減らさない
        return plan.extra;
    };
    assert(extra(3, 6, 0xF, false) == 3 && k[0] == Duplicate && k[1] == Wrap && k[2] == Store);
    // ベル袋: 返済が先頭。
    assert(extra(2, 6, 0xF, true) == 4 && k[0] == RepayLoan && k[1] == Duplicate && k[2] == Wrap && k[3] == Store);
    // 6 行に収まる分だけ。元の行で埋まる品には足さない。
    assert(extra(5, 6, 0xF, true) == 1 && k[0] == RepayLoan);
    assert(extra(6, 6, 0xF, false) == 0);
    // 窓の行の数が 6 より少なければ、その数まで。7 以上でも 6 まで。
    assert(extra(2, 3, 0xF, false) == 1 && k[0] == Duplicate);
    assert(extra(2, 9, 0xF, false) == 3);
    // 選んだ行だけ。たべる・じめんにおく（bit4・5）は行を足さない。
    assert(extra(2, 6, 0x30, false) == 0);
    assert(extra(2, 6, 0x4, false) == 1 && k[0] == Store);
    assert(extra(2, 6, 0x8, false) == 0);
    // 指定（bit6）: どの品でも、足す行の最後（取消のすぐ上）に必ず入る。行は 6 を超えず、減るのは埋まっている時の 1 行だけ。
    static_assert(BitOf(Pick) == 0x40 && OwnBits == 0x1CF && AllBits == 0x1FF && BitOf(Bury) == 0x80 && BitOf(ShowOff) == 0x100);
    for (unsigned count = 1; count <= 6; ++count) for (unsigned mask = 0; mask <= AllBits; ++mask) for (const bool bag : {false, true}) {
        const auto plan = PlanRows(count, 6, mask, bag, k);
        assert(plan.kept + plan.extra <= 6 && plan.kept >= 1);
        if (!(mask & BitOf(Pick))) { assert(plan.kept == count); continue; }
        assert(plan.extra >= 1 && k[plan.extra - 1] == Pick && plan.kept == (count == 6 ? 5 : count));
    }
    // うめる・みせびらかす: ゲームが自分で出す時・絵の無い品・包んだ品には足さない。
    constexpr unsigned Both = 0x180;
    constexpr Scene field{true, true, true, true, false, 1};
    const auto with = [&](auto change) { Scene s = field; change(s); return Offered(Both, s); };
    static_assert(Offered(Both, field) == Both && Offered(0x4F, field) == 0x4F);
    assert(with([](Scene &s) { s.plain = false; }) == 0 && with([](Scene &s) { s.model = false; }) == 0);
    assert(with([](Scene &s) { s.hole = false; }) == 0x100 && with([](Scene &s) { s.outdoor = false; }) == 0x100);
    assert(with([](Scene &s) { s.buriable = true; }) == 0x100);
    for (const unsigned category : {36u, 38u, 39u, 40u, 152u, 154u}) assert(with([&](Scene &s) { s.category = category; }) == 0x80);
    assert(with([](Scene &s) { s.category = 37; }) == Both);
    assert(with([](Scene &s) { s.category = 36; s.outdoor = false; }) == 0x100 && with([](Scene &s) { s.category = 152; s.outdoor = false; }) == 0);
    assert(extra(3, 6, 0x180, false) == 2 && k[0] == Bury && k[1] == ShowOff);
    assert(extra(5, 6, 0x187, false) == 1 && k[0] == Duplicate && extra(6, 6, 0x180, false) == 0);
    auto plan = PlanRows(5, 6, 0x4F, true, k); // 残り 1 行は、ほかの自前の行より指定が先
    assert(plan.kept == 5 && plan.extra == 1 && k[0] == Pick);
    plan = PlanRows(4, 6, 0x4F, false, k);
    assert(plan.kept == 4 && plan.extra == 2 && k[0] == Duplicate && k[1] == Pick);
    plan = PlanRows(1, 1, 0x4F, false, k); // 2 行無い窓には入れない
    assert(plan.kept == 1 && plan.extra == 0);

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
