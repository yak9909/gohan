#pragma once
#include <cstdint>

namespace gohan::game::card::country {
// 純正国名表の有効欄。値は一覧の行番号ではなく国ID。
constexpr bool ValidCountry(unsigned id) {
    return id == 1 || (id >= 8 && id <= 52) || (id >= 64 && id <= 127) ||
           id == 136 || id == 153 || id == 156 || id == 168 || id == 169 || id == 174 || id == 184 || id == 185;
}
struct Location {
    std::uint8_t country = 0, region = 0;
    constexpr bool operator==(const Location &) const = default;
};
constexpr bool Update(Location &current, Location old, unsigned id, bool accepted, bool owns) {
    if (!accepted || !owns || current != old || !ValidCountry(id)) return false;
    // 地域番号は国ごとの別表。別国にする時だけ未選択にし、同じ国なら地域も維持。
    if (current.country != id) current = {std::uint8_t(id), 0};
    return true;
}
enum class PollResult { Pending, Finished, Failed };
bool Wire();
void RequestShutdown();
void Shutdown();
bool CanBegin(std::uintptr_t owner);
bool Begin(std::uintptr_t owner);
bool Busy();
PollResult Step();
void Abort();
} // namespace gohan::game::card::country