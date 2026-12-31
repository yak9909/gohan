#include "game/inventory_options_rules.hpp"

namespace gohan::game::inventory_options {
RowPlan PlanRows(unsigned count, unsigned capacity, unsigned mask, bool bellBag, Kind out[KindCount]) {
    static constexpr Kind normal[] = {Duplicate, Wrap, Store, Bury, ShowOff, RepayLoan};
    static constexpr Kind bag[] = {RepayLoan, Duplicate, Wrap, Store, Bury, ShowOff};
    const unsigned limit = capacity < MaxRows ? capacity : MaxRows;
    const bool pick = (mask & BitOf(Pick)) && limit >= 2; // 取消と並べて 2 行要る
    const unsigned room = limit - (pick ? 1 : 0);
    RowPlan plan{pick && count > room ? room : count, 0};
    for (const Kind kind : bellBag ? bag : normal) {
        // 元の行で埋まる品にも取消を残す（足すのは上限の手前まで）。
        if (plan.kept + plan.extra < room && (mask & BitOf(kind)) && (kind != RepayLoan || bellBag)) out[plan.extra++] = kind;
    }
    if (pick) out[plan.extra++] = Pick;
    return plan;
}

int FindRawEmpty(const std::uint32_t *slots, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        if (IsEmptyItem(slots[i])) return static_cast<int>(i);
    return -1;
}

Repay RepayWithBag(std::int32_t money, std::int32_t debt, std::int32_t bank) {
    if (money <= 0 || debt <= 0 || bank < 0 || bank > BankLimit) return {RepayResult::Invalid, debt, bank};
    const std::int32_t paid = money < debt ? money : debt, extra = money - paid;
    // 返済を超えた分が貯金に入らない時は、ベル袋を消さない。
    if (extra > BankLimit - bank) return {RepayResult::BankFull, debt, bank};
    return {RepayResult::Done, debt - paid, bank + extra};
}
} // namespace gohan::game::inventory_options
