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
// 純正の文字数上限と保存欄の終端に従い、余剰の古い文字を初期値に含めない。
constexpr Name InitialName(const Name &source, unsigned limit) {
    Name seed{};
    for (unsigned i = 0; i < limit && i + 1 < seed.size() && source[i]; ++i) seed[i] = source[i];
    return seed;
}
bool AcceptedName(unsigned result, const Name &input, unsigned limit, Name &out);
bool UpdateName(NamedId &current, const NamedId &original, const Name &accepted);
bool UpdateTown(NamedId &town, NamedId &residentTown, const NamedId &originalTown,
                const NamedId &originalResidentTown, const Name &accepted);
constexpr bool ValidBirthday(unsigned month, unsigned day) {
    constexpr unsigned days[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month >= 1 && month <= 12 && day >= 1 && day <= days[month - 1];
}
struct Birthday {
    unsigned month, day;
    constexpr bool operator==(const Birthday &) const = default;
};
constexpr Birthday InitialBirthday(Birthday current, Birthday nativeDefault) {
    if (ValidBirthday(current.month, current.day)) return current;
    return ValidBirthday(nativeDefault.month, nativeDefault.day) ? nativeDefault : Birthday{1, 1};
}
constexpr bool AcceptBirthday(unsigned result, unsigned month, unsigned day) {
    return result == 1 && ValidBirthday(month, day);
}

// プロセス管理表の生存照合で得た、アドレスと世代を含む識別値。
struct ActorToken {
    std::uintptr_t address = 0;
    std::uint32_t process = 0;
    constexpr bool operator==(const ActorToken &) const = default;
};
constexpr bool SameActor(ActorToken saved, ActorToken live) {
    return saved.address && saved == live;
}
constexpr unsigned ProcessSlot(std::uint32_t process) {
    const unsigned low = process & 0x3FFu;
    return process >= 0x400 && low < 0x200 ? low + 0x200 : low;
}
constexpr bool BirthdayRequest(bool accepted, bool empty, bool noKeyboard, unsigned state,
                               unsigned menu, unsigned arg, unsigned title) {
    return accepted && empty && noKeyboard && state == 2 && menu == 49 && !arg && title == 79;
}
constexpr unsigned ShutdownMode(Field field, unsigned mode) {
    if ((field == Field::Town && mode == 1) || (field == Field::Player && mode == 0)) return 2;
    return field == Field::Birthday && mode == 49 ? 50 : mode;
}
enum class PollResult { Pending, Finished, Failed };
// 名前入力の mode10 は夢入力とフックを共有。所有判定は observer 側でも行う。
using NameObserver = void (*)(std::uintptr_t);
bool SetNameObserver(NameObserver started, NameObserver finishing, NameObserver finished);
// 純正の出力枠を初期値として設定。値はコピーし、呼出元へのポインタは残さない。
bool SeedNativeName(const std::uint16_t *text, unsigned length);
bool Wire();
// ゲーム外スレッドから通知する。画面やsessionを変更しない。
void RequestShutdown();
// 最終解除。呼出元は停止済み・活動中のコールバックなしを保証する。
void Shutdown();
bool Supports(Field field);
bool Busy();
// カードが閉じ切り、下画面を戻さずに保持している時だけ始める。復帰は呼出元が担当する。
bool Begin(Field field, std::uintptr_t localPlayer);
PollResult Step();
// 自分のセッションのみ取り消し要求。Stepを続け、Busyが下りてからフックを外す。
void Abort();
} // namespace gohan::game::card::registration