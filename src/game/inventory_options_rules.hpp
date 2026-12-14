#pragma once
#include <cstdint>

// 持ち物の選択肢を増やす: ゲームを呼ばない規則（PC で試験する）。
namespace gohan::game::inventory_options {
enum Kind : std::uint8_t { Duplicate = 0, Wrap = 1, Store = 2, RepayLoan = 3, KindCount = 4 };
constexpr std::uint32_t EmptyId = 0x7FFE;
constexpr std::int32_t BankLimit = 999999999;
constexpr unsigned MaxRows = 6;

// 元の行の数 count（取消を含む）に足す行を並べる。ベル袋は返済を先頭に。行は capacity と 6 の小さい方まで。
// 返済はベル袋だけ。mask の bit n が Kind n。戻り値は足す行の数。
unsigned PlanRows(unsigned count, unsigned capacity, unsigned mask, bool bellBag, Kind out[KindCount]);

// 品の番号の下位 15 ビットが空きの値の、最初の枠。無ければ -1（ボツアイテムを空きとみなさない）。
int FindRawEmpty(const std::uint32_t *slots, unsigned count);
inline bool IsEmptyItem(std::uint32_t item) { return (item & 0x7FFFu) == EmptyId; }

enum class RepayResult { Done, Invalid, BankFull };
struct Repay {
    RepayResult result;
    std::int32_t debt, bank;
};
// 袋の金額 money でローンを返し、余りを貯金へ。余りが貯金の上限を超える時は何も変えない。
Repay RepayWithBag(std::int32_t money, std::int32_t debt, std::int32_t bank);
} // namespace gohan::game::inventory_options
