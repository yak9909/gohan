#pragma once
#include "game/card_native.hpp"
#include <array>
#include <cstdint>

namespace gohan::game::card::registration {
// 純正の識別子と名前欄は別。名前変更で識別子・言語・末尾の属性を振り直さない。
using Name = std::array<std::uint16_t, 9>;
struct NamedId {
    std::uint16_t id = 0;
    Name name{};
    std::uint8_t locale = 0, attribute = 0;
    bool operator==(const NamedId &) const = default;
};
static_assert(sizeof(NamedId) == 22);
bool AcceptedName(unsigned result, const Name &input, unsigned limit, Name &out);
bool UpdateName(NamedId &current, const NamedId &original, const Name &accepted);
bool UpdateTown(NamedId &town, NamedId &residentTown, const NamedId &originalTown,
                const NamedId &originalResidentTown, const Name &accepted);
constexpr bool ValidBirthday(unsigned month, unsigned day) {
    constexpr unsigned days[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month >= 1 && month <= 12 && day >= 1 && day <= days[month - 1];
}
constexpr bool AcceptBirthday(unsigned result, unsigned month, unsigned day) {
    return result == 1 && ValidBirthday(month, day);
}

enum class PollResult { Pending, Finished, Failed };
bool Wire();
void Shutdown();
bool Supports(Field field);
bool Busy();
// カードが閉じ切り、下画面を戻さずに保持している時だけ始める。復帰は呼出元が担当する。
bool Begin(Field field, std::uintptr_t localPlayer);
PollResult Step();
// 自分のセッションのみ取り消し要求。Stepを続け、Busyが下りてからフックを外す。
void Abort();
} // namespace gohan::game::card::registration