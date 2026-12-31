#pragma once
#include <cstdint>

// 持ち物の選択肢を増やす: ゲームを呼ばない規則（PC で試験する）。
namespace gohan::game::inventory_options {
enum Kind : std::uint8_t { Duplicate = 0, Wrap = 1, Store = 2, RepayLoan = 3, Pick = 4, Bury = 5, ShowOff = 6, KindCount = 7 };
// メニューの選択肢の並び。ゲーム自身の行を出す 2 つ（たべる・じめんにおく）が、間に入る。
constexpr unsigned EatBit = 1u << 4, DropBit = 1u << 5, AllBits = 0x1FF;
constexpr unsigned BitOf(Kind kind) { return 1u << (kind >= Pick ? unsigned(kind) + 2 : unsigned(kind)); }
constexpr unsigned OwnBits = AllBits & ~(EatBit | DropBit);
constexpr std::uint32_t EmptyId = 0x7FFE;
constexpr std::int32_t BankLimit = 999999999;
constexpr unsigned MaxRows = 6;

// うめる・みせびらかす は、行だけを自前で足し、選んだ後はゲームの動作に任せる。ゲームの条件を外す書き替えにすると、行が 6 を超えて、組み立ての置き場をはみ出す品がある。
constexpr std::uint32_t GameBury = 2, GameShowOff = 14; // ゲームの動作の番号
// 今の場面で、ゲームが自分では出さない時だけ足す。
struct Scene {
    bool plain;      // 包み・手紙などの旗が無い
    bool outdoor, hole; // 屋外 / スコップを持ち、向いた側に穴がある
    bool model;      // ゲームが絵を出せる品（無い品で動きを始めると止まる）
    bool buriable;   // ゲームが「うめる」を出す品
    unsigned category;
};
constexpr bool GameShows(const Scene &s) {
    return s.category == 152 || s.category == 154 || (s.outdoor && (s.category == 36 || (s.category >= 38 && s.category <= 40)));
}
constexpr unsigned Offered(unsigned mask, const Scene &s) {
    if (!(s.plain && s.model && s.outdoor && s.hole && !s.buriable)) mask &= ~BitOf(Bury);
    if (!(s.plain && s.model && !GameShows(s))) mask &= ~BitOf(ShowOff);
    return mask;
}

// 元の行の数 count（取消を含む）に足す行を並べる。ベル袋は返済を先頭に。行は capacity と 6 の小さい方まで。返済はベル袋だけ。
// 指定（Pick）は必ず取消のすぐ上に入れる。空きが無ければ、取消のすぐ上の元の行を 1 つ外す。
struct RowPlan {
    unsigned kept = 0;  // 残す元の行の数（取消を含む）
    unsigned extra = 0; // 足す行の数
};
RowPlan PlanRows(unsigned count, unsigned capacity, unsigned mask, bool bellBag, Kind out[KindCount]);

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
