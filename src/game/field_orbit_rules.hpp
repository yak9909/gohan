#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// 屋外のカメラを、プレイヤーを中心に回す計算。ゲームに触らず、PC で試験する。
namespace gohan::game::field_orbit {
inline constexpr float Degree = 0.017453292f, FullTurn = 6.2831853f;
// 見ている所から目までの、見下ろす角・向き（どちらもラジアン）と距離。向き 0 は、手前（南）から見る元の向き。
struct Pose { float pitch = 0, yaw = 0, distance = 0; };
struct Curve { float radius = 0, degrees = 0; }; // 村の丸み: 半径と、奥行き 1 あたりの角度

// 丸い村では、目は地面の丸みに沿って手前へ下がるので、見かけの角はゲームの値より浅い。平らにした時も同じ見え方になる値。
// height: 見ている所の高さ
inline Pose Straighten(const Pose &pose, float height, const Curve &curve) {
    if (!(curve.radius > 1) || !(curve.degrees > 0)) return pose;
    const float eye = curve.radius + height + pose.distance * std::sin(pose.pitch);
    const float angle = pose.distance * std::cos(pose.pitch) * curve.degrees * Degree;
    const float up = std::cos(angle) * eye - (curve.radius + height), away = std::sin(angle) * eye;
    if (!(up > 0) || !(away > 0)) return pose;
    return {std::atan2(up, away), pose.yaw, std::sqrt(up * up + away * away)};
}
struct Input {
    float turn = 0, tilt = 0, zoom = 0; // -1〜1。右・上から・遠ざける、が正
    bool reset = false;                 // 元の向きへ戻す
};
class Orbit {
  public:
    static constexpr float LeastPitch = 4 * Degree, MostPitch = 85 * Degree, LeastDistance = 80, MostDistance = 1200;
    void Clear() { *this = Orbit{}; }
    // 1 フレーム。active: 動かしてよい見せ方か。違う間（会話の寄りなど）は、少しずつ元のカメラへ譲る。
    void Step(const Input &in, bool active, const Pose &base) {
        share_ = std::clamp(share_ + (active ? Blend : -Blend), 0.0f, 1.0f);
        if (!active) { turn_ = tilt_ = zoom_ = 0; return; }
        if (in.reset) returning_ = true;
        else if (in.turn || in.tilt || in.zoom) returning_ = false;
        turn_ = Approach(turn_, in.turn);
        tilt_ = Approach(tilt_, in.tilt);
        zoom_ = Approach(zoom_, in.zoom);
        yaw_ += turn_ * TurnSpeed;
        if (yaw_ > FullTurn / 2) yaw_ -= FullTurn;
        if (yaw_ < -FullTurn / 2) yaw_ += FullTurn;
        pitch_ += tilt_ * TiltSpeed;
        scale_ *= 1 + zoom_ * ZoomSpeed;
        if (returning_) {
            yaw_ *= Return; pitch_ *= Return; scale_ = 1 + (scale_ - 1) * Return;
            if (std::fabs(yaw_) < 0.002f && std::fabs(pitch_) < 0.002f && std::fabs(scale_ - 1) < 0.002f) { yaw_ = pitch_ = 0; scale_ = 1; returning_ = false; }
        }
        // 端で押し続けた分を溜めない
        if (base.distance > 1) {
            pitch_ = std::clamp(base.pitch + pitch_, LeastPitch, std::max(MostPitch, base.pitch)) - base.pitch;
            scale_ = std::clamp(base.distance * scale_, LeastDistance, std::max(MostDistance, base.distance)) / base.distance;
        }
    }
    bool Moved() const { return share_ > 0 && (yaw_ || pitch_ || scale_ != 1); }
    Pose Apply(const Pose &base) const {
        const float s = share_ * share_ * (3 - 2 * share_);
        return {base.pitch + pitch_ * s, base.yaw + yaw_ * s, base.distance * (1 + (scale_ - 1) * s)};
    }

  private:
    static constexpr float TurnSpeed = 3 * Degree, TiltSpeed = 1.5f * Degree, ZoomSpeed = 0.025f, Accelerate = 0.15f, Blend = 1.0f / 16, Return = 0.8f;
    static float Approach(float value, float target) { return value + std::clamp(target - value, -Accelerate, Accelerate); }
    float yaw_ = 0, pitch_ = 0, scale_ = 1; // 元のカメラからの差
    float turn_ = 0, tilt_ = 0, zoom_ = 0, share_ = 0;
    bool returning_ = false;
};
constexpr float FromUnits(std::uint16_t units) { return float(units) * (FullTurn / 65536); }
inline std::uint16_t ToUnits(float radians) { return std::uint16_t(std::int32_t(std::lround(radians * (65536 / FullTurn)))); }
} // namespace gohan::game::field_orbit
