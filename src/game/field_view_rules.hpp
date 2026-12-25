#pragma once
#include <cstdint>

// 屋外のカメラの画角を替える・戻す判断。ゲームに触らず、PC で試験する。
namespace gohan::game::field_view {
inline constexpr float RadiansPerDegree = 0.017453292f; // ゲームが度から直す時と同じ値
struct Lens { float near_clip, far_clip, angle, aspect; }; // angle は縦の画角（ラジアン）

class LensKeeper {
  public:
    // camera: 今の場面のカメラ（無ければ 0）。original: その場面の元の画角。true なら out を書く。
    // カメラは場面ごとに作り直され、元の画角で始まる。書いた値が残っているかを見て、違えば書き直す。
    bool Next(std::uintptr_t camera, const Lens &now, float original, bool want, float target, Lens &out) {
        if (!camera) { camera_ = 0; return false; }
        out = now;
        if (want) {
            camera_ = camera;
            written_ = target;
            out.angle = target;
            return now.angle != target;
        }
        // 自分が書いた物だけを戻す。場面が変わっていれば、もう元の値になっている。
        const bool mine = camera_ == camera && now.angle == written_;
        camera_ = 0;
        out.angle = original;
        return mine && now.angle != original;
    }

  private:
    std::uintptr_t camera_ = 0;
    float written_ = 0;
};
} // namespace gohan::game::field_view
