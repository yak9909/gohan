#pragma once
#include <cmath>
#include <cstdint>

// 室内カメラの動き（ゲームのメモリに触れない計算）。ハッピーホームデザイナーの、部屋の中の普通の操作に合わせる。
// 左右は向きの速さを、上下は近い〜遠いの位置（0〜3）の速さを、押している間に上げ、離すと下げる。
namespace gohan::game::room_camera::rules {
inline constexpr std::uint32_t HeldUp = 0x10000, HeldDown = 0x20000, HeldLeft = 0x40000, HeldRight = 0x80000;

struct State {
    float yaw_velocity, zoom_velocity, zoom;
    std::uint16_t yaw; // 0x10000 で 1 周
};
// 注視点のずれ・距離・見下ろす角・向き。ゲームのカメラの 1 段分の値と同じ並び。
struct Profile {
    float x, y, z, distance;
    std::uint16_t pitch, yaw;
};
static_assert(sizeof(Profile) == 20);
struct Pan { float x, z; };

// 位置 0〜3 の 4 点（高さ・距離・角）を通る 3 次の曲線。[次数][区間]。
struct CurvePoint { float y, distance; int pitch; };
inline constexpr CurvePoint Curve[4][4] = {
    {{-10.0f, 220.0f, 5097}, {0.0f, 330.0f, 6371}, {0.0f, 500.0f, 10922}, {5.0f, 500.0f, 1820}},
    {{13.0f, 82.6666641f, -509}, {4.0f, 164.666672f, 4842}, {1.0f, 98.6666641f, -1384}, {0.0f, 0.0f, 0}},
    {{0.0f, 0.0f, 0}, {-9.0f, 82.0f, 5351}, {6.0f, -148.0f, -11577}, {0.0f, 0.0f, 0}},
    {{-3.0f, 27.333334f, 1783}, {5.0f, -76.6666641f, -5642}, {-2.0f, 49.3333321f, 3859}, {0.0f, 0.0f, 0}},
};
inline constexpr float SegmentSteps[3] = {0.0700000003f, 0.0599999987f, 0.0799999982f}; // 区間ごとの 1 フレームの動き
inline constexpr float AngleUnits = 182.044449f;                                         // 1 度

inline float Approach(float value, float target, float step) {
    if (value < target) {
        value += step;
        return value > target ? target : value;
    }
    if (value > target) {
        value -= step;
        return value < target ? target : value;
    }
    return value;
}
// 1 フレーム進める。
inline void Step(State &s, std::uint32_t held) {
    const float yaw_target = (held & HeldLeft) ? -1.0f : (held & HeldRight) ? 1.0f : 0.0f;
    s.yaw_velocity = Approach(s.yaw_velocity, yaw_target, yaw_target != 0.0f ? 0.2f : 0.1f);
    s.yaw = static_cast<std::uint16_t>(s.yaw + static_cast<int>((s.yaw_velocity * 3.0f) * AngleUnits));

    int segment = static_cast<int>(s.zoom);
    if (segment > 2) segment = 2;
    // 端に着く前に止まれるよう、今の速さで止まるまでの距離が残りより長くなったら、押していても減速する。
    float zoom_target = 0.0f, acceleration = 0.0714285746f;
    if (held & HeldDown) {
        if ((s.zoom_velocity * 13.0f) * 0.04f < 3.0f - s.zoom) { zoom_target = 1.0f; acceleration = 0.2f; }
    } else if (held & HeldUp) {
        if ((s.zoom_velocity * 13.0f) * -0.035f < s.zoom) { zoom_target = -1.0f; acceleration = 0.2f; }
    }
    s.zoom_velocity = Approach(s.zoom_velocity, zoom_target, acceleration);
    s.zoom += s.zoom_velocity * SegmentSteps[segment];
    if (s.zoom < 0.0f) s.zoom = 0.0f;
    else if (s.zoom > 3.0f) s.zoom = 3.0f;
}
// 今の位置のカメラの値。角は次数ごとに整数へ切り捨てる。
inline Profile Sample(const State &s) {
    const int segment = static_cast<int>(s.zoom);
    const float fraction = s.zoom - static_cast<float>(segment);
    CurvePoint value = Curve[0][segment];
    if (fraction != 0.0f) {
        value = Curve[3][segment];
        for (int degree = 2; degree >= 0; --degree) {
            const auto &next = Curve[degree][segment];
            value.y = value.y * fraction + next.y;
            value.distance = value.distance * fraction + next.distance;
            value.pitch = static_cast<int>(static_cast<float>(value.pitch) * fraction) + next.pitch;
        }
    }
    return {0.0f, value.y, 0.0f, value.distance, static_cast<std::uint16_t>(value.pitch), s.yaw};
}
// スライドパッド（-1〜1、右と上が正）で、見ている向きに合わせて注視点を動かす。
inline void MovePan(Pan &pan, float right, float up, float sine, float cosine) {
    const float length2 = right * right + up * up;
    if (length2 < 0.0225f) return; // 中央の遊び 15%
    if (length2 > 1.0f) {
        const float inverse = 1.0f / std::sqrt(length2);
        right *= inverse;
        up *= inverse;
    }
    pan.x += 6.0f * (right * cosine - up * sine);
    pan.z += 6.0f * (-right * sine - up * cosine);
}
} // namespace gohan::game::room_camera::rules
