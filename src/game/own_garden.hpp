#pragma once
#include "game/card_owner.hpp"

namespace gohan::game {
// 値を見せるためだけの、自分の村の保存データ。屋内や通信中でも返す。旅先では 0。
// 書く時は、場面・通信・保存の条件を別に確かめる。
inline std::uintptr_t OwnGardenForRead() {
    using namespace card;
    std::uintptr_t garden = 0;
    if (!memory::Readable(generated::g_GardenSaveBasePtr_addr, sizeof(garden))) return 0;
    garden = *reinterpret_cast<const std::uintptr_t *>(generated::g_GardenSaveBasePtr_addr);
    const auto owner = owner_check::Local();
    return owner && !owner_check::Cached(owner) && owner_check::Owns(owner, garden) ? garden : 0;
}
} // namespace gohan::game
