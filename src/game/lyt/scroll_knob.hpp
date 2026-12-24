#pragma once
#include <algorithm>

// 縦のスクロールバーのつまみの位置。座標は画面の画素で、バーの中心が 0、上が正。
namespace gohan::game::lyt {
struct ScrollKnob {
    static constexpr float End = 54, Core = 5.6f, Cap = 11; // つまみの芯が動ける範囲（±）・芯の長さ・芯の外で掴める幅
    static constexpr int Arrow = 72, ArrowHeight = 20;      // 矢印の中心（±）と、触れる高さ
    static constexpr int TrackHeight = 124, TouchWidth = 26; // 溝の触れる大きさ
    int total = 0, visible = 0;
    bool operator==(const ScrollKnob &) const = default;

    bool Shown() const { return total > visible; }
    int Last() const { return std::max(0, total - visible); }
    float Centre(float row) const { return End - Core / 2 - (Last() ? row * (2 * End - Core) / float(Last()) : 0); }
    float RowAt(float centre) const { return Last() ? std::clamp((End - Core / 2 - centre) * float(Last()) / (2 * End - Core), 0.0f, float(Last())) : 0; }
    bool Holds(float y, float row) const { return Shown() && y >= Centre(row) - Core / 2 - Cap && y <= Centre(row) + Core / 2 + Cap; }
};
} // namespace gohan::game::lyt
