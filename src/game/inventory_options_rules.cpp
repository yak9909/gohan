#include "game/inventory_options_rules.hpp"

namespace gohan::game::inventory_options {
unsigned PlanRows(unsigned count, unsigned capacity, unsigned mask, bool bellBag, Kind out[KindCount]) {
    static constexpr Kind normal[KindCount] = {Duplicate, Wrap, Store, RepayLoan};
    static constexpr Kind bag[KindCount] = {RepayLoan, Duplicate, Wrap, Store};
    const Kind *order = bellBag ? bag : normal;
    const unsigned limit = capacity < MaxRows ? capacity : MaxRows;
    unsigned n = 0;
    for (unsigned i = 0; i < KindCount; ++i) {
        const Kind kind = order[i];
        // 元の行で埋まる品にも取消を残す（足すのは上限の手前まで）。
        if (count + n < limit && (mask & (1u << kind)) && (kind != RepayLoan || bellBag)) out[n++] = kind;
    }
    return n;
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
