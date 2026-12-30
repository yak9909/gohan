#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

namespace gohan::game::town_grass_type {
inline constexpr int Count = 3;
inline constexpr bool Valid(int value) { return value >= 0 && value < Count; }

// 村の種類の1バイトだけを扱う。海・崖・マスごとのしばふの濃さは別。
// 所有者と場面はメニューを開いた時のものと同じでなければならない。
struct View {
    std::uint8_t *field = nullptr;
    std::uintptr_t owner = 0, scene = 0, actor = 0;
    bool safe = false;
    std::uint16_t player_id = 0, town_id = 0;
    std::uintptr_t net = 0;
};
struct Snapshot { View view; std::uint8_t value = 0; };
inline bool Safe(const View &view) {
    return view.safe && view.field && view.owner && view.scene && view.actor && view.player_id && view.town_id && view.net;
}
inline bool ReadChoice(const View &view, Snapshot &snapshot, int &choice) {
    snapshot = {};
    if (!Safe(view) || !Valid(*view.field)) return false;
    snapshot = {view, *view.field};
    choice = snapshot.value;
    return true;
}
inline Result ApplyChoice(const View &view, Snapshot &snapshot, int choice) {
    if (!Valid(choice)) return Result::Unsupported;
    const auto &previous = snapshot.view;
    if (!Safe(view) || !Safe(previous) || view.field != previous.field || view.owner != previous.owner ||
        view.scene != previous.scene || view.actor != previous.actor || view.player_id != previous.player_id ||
        view.town_id != previous.town_id || view.net != previous.net || *view.field != snapshot.value || !Valid(*view.field)) {
        snapshot = {};
        return Result::NotReady;
    }
    const auto value = static_cast<std::uint8_t>(choice);
    if (value != snapshot.value) *view.field = value;
    snapshot.value = value;
    return Result::Ok;
}
// ゲーム領域へ書いた後も、読めなかったり期待した値でなければ成功扱いにしない。
template<class Readback> Result ApplyVerified(const View &view, Snapshot &snapshot, int choice, Readback readback) {
    const auto result = ApplyChoice(view, snapshot, choice);
    if (result != Result::Ok) return result;
    std::uint8_t value = 0;
    if (!readback(view.field, value) || value != snapshot.value) {
        snapshot = {};
        return Result::Failed;
    }
    return Result::Ok;
}
bool Wire();
void Shutdown();
bool Read(std::int32_t *choice);
Result Write(std::int32_t choice);
} // namespace gohan::game::town_grass_type
