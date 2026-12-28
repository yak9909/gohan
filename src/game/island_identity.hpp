#pragma once
#include "game/island_session_types.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace gohan::game::island_identity {
// ゲーム内の住人IDと村IDの組（上位16bit=村）。アカウントIDではなく、世界での一意性は保証しない。
using PlayerId = std::uint32_t;
constexpr PlayerId MakePlayerId(std::uint16_t player, std::uint16_t town) {
    return island_sessions::ResidentKey(player, town);
}
constexpr bool ValidPlayerId(PlayerId value) { return (value & 0xFFFFu) && (value >> 16); }
constexpr PlayerId ParsePlayerId(std::string_view value) {
    if (value.size() != 8) return 0;
    PlayerId result = 0;
    for (const char c : value) {
        const unsigned digit = c >= '0' && c <= '9' ? unsigned(c - '0') :
            c >= 'a' && c <= 'f' ? unsigned(c - 'a') + 10 :
            c >= 'A' && c <= 'F' ? unsigned(c - 'A') + 10 : 16;
        if (digit >= 16) return 0;
        result = (result << 4) | digit;
    }
    return ValidPlayerId(result) ? result : 0;
}
constexpr std::array<char, 9> HexId(std::uint32_t id) {
    std::array<char, 9> out{};
    for (unsigned i = 0; i < 8; ++i) out[i] = "0123456789ABCDEF"[(id >> (28 - 4 * i)) & 15u];
    return out;
}
struct Resident {
    PlayerId id = 0;
    std::array<char16_t, 9> name{};
    bool operator==(const Resident &) const = default;
};
struct Snapshot {
    std::uint32_t session = 0; // 一覧と同じ純正セッション番号
    std::array<Resident, 4> players{}; // 純正の通信スロット順。未取得は空欄。
    bool operator==(const Snapshot &) const = default;
};
bool Wire();
// ゲームの毎フレーム処理からのみ。その時の受信済値だけを読み、通信要求は発行しない。
// 場面・通信の成立を証明できない時は、空にして false を返す。
bool Read(Snapshot &out);
}
