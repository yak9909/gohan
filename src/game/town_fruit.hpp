#pragma once
#include <cstdint>
#include "game/patch_set.hpp"

namespace gohan::game::town_fruit {
// 村の作成時に選ぶ通常の果物だけを扱う。ID はゲーム内の並び。
inline constexpr std::uint16_t First = 0x2001;
inline constexpr int Count = 5;
inline constexpr bool ValidChoice(int choice) { return choice >= 0 && choice < Count; }
inline constexpr bool ValidId(std::uint16_t id) { return id >= First && id < First + Count; }

struct Field { std::uint16_t id, flags; };
static_assert(sizeof(Field) == 4 && offsetof(Field, flags) == 2);
// 読んだ村と現在の村が同じであることを確かめてから、ID の半語だけを替える。
struct View { Field *field = nullptr; bool safe = false; };
struct Snapshot { Field *field = nullptr; std::uint16_t id = 0; };
inline bool ReadChoice(const View &view, Snapshot &snapshot, int &choice) {
    snapshot = {};
    if (!view.safe || !view.field || view.field->flags || !ValidId(view.field->id)) return false;
    snapshot = {view.field, view.field->id};
    choice = snapshot.id - First;
    return true;
}
inline Result ApplyChoice(const View &view, Snapshot &snapshot, int choice) {
    if (!ValidChoice(choice)) return Result::Unsupported;
    if (!view.safe || !view.field || view.field != snapshot.field) return Result::NotReady;
    if (view.field->flags || !ValidId(view.field->id) || view.field->id != snapshot.id) return Result::NotReady;
    const auto id = static_cast<std::uint16_t>(First + choice);
    if (id != snapshot.id) view.field->id = id;
    snapshot.id = id;
    return Result::Ok;
}

bool Wire();
void Shutdown();
bool Read(std::int32_t *choice);
Result Write(std::int32_t choice);
} // namespace gohan::game::town_fruit
