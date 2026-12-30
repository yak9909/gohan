#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace gohan::game::card {
enum class Field { None, Town, Player, Birthday, Dream, Country, RegistrationDate };
enum class InputKind { Name, Date, Number };
struct InputRoute {
    InputKind kind;
    unsigned mode;
};
// ゲームの登録・入力用画面の種類。呼出契約が別に確定して初めて使用できる。
constexpr InputRoute Route(Field field) {
    switch (field) {
        case Field::Town: return {InputKind::Name, 1};
        case Field::Player: return {InputKind::Name, 0};
        case Field::Birthday: return {InputKind::Date, 49};
        case Field::RegistrationDate: return {InputKind::Date, 46};
        case Field::Dream: return {InputKind::Name, 10};
        default: return {InputKind::Name, 11};
    }
}
inline constexpr std::array TextPanes{
    "T_vill_00", "T_plyr_00", "T_brth_00", "T_dream_00", "S_dream_00", "T_nmb_00", "S_nmb_00", "T_cntry_00", "T_rgstrtion_00"
};
constexpr Field TextField(std::string_view pane) {
    if (pane == "T_vill_00") return Field::Town;
    if (pane == "T_plyr_00") return Field::Player;
    if (pane == "T_brth_00") return Field::Birthday;
    if (pane == "T_cntry_00") return Field::Country;
    if (pane == "T_rgstrtion_00") return Field::RegistrationDate;
    if (pane == "T_dream_00" || pane == "S_dream_00" || pane == "T_nmb_00" || pane == "S_nmb_00") return Field::Dream;
    return Field::None;
}
// 画面から読んだ本人と現在の本人が一致していて、本人の保存先が安定していること。
struct Identity {
    std::uintptr_t passport = 0, displayedPlayer = 0, localPlayer = 0;
    bool ownScreen = false, neutral = false, stable = false;
    bool Own() const {
        return ownScreen && stable && passport && localPlayer && localPlayer == displayedPlayer;
    }
};
struct HitTest {
    bool (*contains)(void *, const char *);
    void *context;
};
// 実際の各テキストをヒット対象にする。別項目の当たりが重なった時は選ばない。
Field HitText(const Identity &, const HitTest &);
// ゲームの下画面座標変換と Pane の当たり判定を使う。押下/決定はここでは行わない。
// 予め画面、所有者、入力状態を照合した呼出元だけが使う読み取り補助。
Field ReadNativeTextHit(const Identity &, unsigned pixelX, unsigned pixelY);
struct RouteContract {
    bool initialization = false, commit = false, cancel = false, returnToCard = false;
    constexpr bool Complete() const { return initialization && commit && cancel && returnToCard; }
};
enum class Phase { Idle, Requested, Input, Returning };
class Session {
public:
    // 「押下中」ではなくゲームのボタンが決定した時に呼ぶ。契約未確定の画面は開かない。
    bool Decide(Field, const Identity &, const RouteContract &);
    bool Opened(std::uintptr_t child, const Identity &);
    bool CanCommit(std::uintptr_t child, const Identity &, unsigned result) const;
    bool TakeCommit(std::uintptr_t child, const Identity &, unsigned result);
    bool Closed(std::uintptr_t child);
    bool Returned(const Identity &);
    void Reset();
    Phase State() const { return phase_; }
    Field Selected() const { return field_; }
private:
    bool SameOwner(const Identity &) const;
    Phase phase_ = Phase::Idle;
    Field field_ = Field::None;
    std::uintptr_t owner_ = 0, child_ = 0;
    bool committed_ = false;
};
} // namespace gohan::game::card
