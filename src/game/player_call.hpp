#pragma once
#include "game/patch_set.hpp"
#include <array>
#include <cstdint>

// 同じ部屋の通信相手を、自分の現在位置へ呼ぶ。一度だけ相手自身の状態を送る。
namespace gohan::game::player_call {
constexpr unsigned Slots = 4, StateBytes = 38, HeaderBytes = 6, QueueBytes = 0x16800;
using Packet = std::array<std::uint8_t, StateBytes>;
using Record = std::array<std::uint8_t, HeaderBytes + StateBytes>;
struct Person {
    std::uintptr_t actor = 0;
    std::uint16_t player = 0, town = 0;
    std::array<char16_t, 10> name{};
    bool Present() const { return actor && player && town; }
    bool Same(const Person &other) const { return Present() && other.Present() && actor == other.actor && player == other.player && town == other.town; }
};
struct Snapshot {
    std::uintptr_t net = 0, scene = 0;
    unsigned own = Slots, room = 0xFF;
    std::array<Person, Slots> people{};
    std::array<float, 3> xyz{};
    bool Ready() const;
};
bool Eligible(const Snapshot &, unsigned target);
bool SameSelection(const Snapshot &selected, const Snapshot &now, unsigned target);
bool BuildRecord(const Snapshot &, unsigned target, const Packet &current, Record &out);
struct QueueState {
    std::uintptr_t base = 0, committed = 0, cursor = 0;
    bool blocked = true;
};
bool CanAppend(const QueueState &);

bool Wire();
bool Read(Snapshot &);
Result Run(const Snapshot &selected, unsigned target);
} // namespace gohan::game::player_call
