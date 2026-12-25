#pragma once
#include <cstdint>

// 下画面の村の地図が建物に付ける印と同じ物を、地形エディターの地図にも出すための表。PC で試験する。
namespace gohan::game::terrain {
struct Mark {
    std::uint8_t x = 0, y = 0, kind = 0; // 建物のマスと、印の種類（ゲームの番号）
    bool operator==(const Mark &) const = default;
};
inline constexpr unsigned MaxMarks = 32;                  // ゲームの地図が出せる数（家 14・ほか 18）
inline constexpr std::uint8_t MarkCamp = 11, MarkWork = 36; // 条件が付く物 / 工事中の公共事業
// 建物の番号 → 印の種類。無ければ負。own: 今のプレイヤーの住人の番号（0〜3）。
constexpr int MarkOf(std::uint16_t id, unsigned own) {
    if (id < 4) return id == own ? 0 : 1;                                   // 自分の家・ほかのプレイヤーの家
    if ((id >= 8 && id <= 17) || (id >= 66 && id <= 75)) return 2;          // 住民の家
    if (id >= 80 && id <= 87) return id < 84 ? 4 : 7;
    if (id >= 144 && id <= 167) return "\x18\x17\x19\x16"[(id - 144) % 4];  // 橋。向きごとに 24・23・25・22
    switch (id) {
    case 76: case 77: return 9;
    case 78: return 6;
    case 88: return 3;
    case 89: return MarkCamp;
    case 90: return 27;
    case 92: return 26;
    case 94: case 96: case 133: case 134: case 137: case 140: return 8;
    case 95: case 198: return 12;
    case 105: return 5;
    default: return -1;
    }
}
// 印の絵。絵は 2 枚あり、どちらも 4×4 に並ぶ。right・up は、マスの位置からのずれ（画素）。turn は左回りの角度。
struct MarkLook { bool second; int column, row, right, up, turn; };
constexpr MarkLook LookOf(std::uint8_t kind) {
    constexpr int Second = 22; // 2 枚目の絵を使う種類の、最初の番号
    if (kind < Second) return {false, kind % 4, kind / 4, 1, 2, 0};
    const int frame = kind - Second;
    if (frame < 4) return {true, 0, 0, frame % 2 ? 0 : 2, 0, 45 * frame}; // 橋は 1 つの絵を回す
    const int tile = frame - 3;
    return {true, tile % 4, tile / 4, frame == 5 ? 4 : 0, frame == 4 ? -7 : frame == 5 ? 0 : 2, 0};
}
} // namespace gohan::game::terrain
