#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// 屋外のカメラの画角を替える・戻す判断。ゲームに触らず、PC で試験する。
namespace gohan::game::field_view {
inline constexpr float RadiansPerDegree = 0.017453292f; // ゲームが度から直す時と同じ値
struct Lens { float near_clip, far_clip, angle, aspect; }; // angle は縦の画角（ラジアン）
// 書いてよい画角。0 度を入れると、ゲームは 1 ÷ 0 の行列を GPU へ渡し、GPU が止まる（実機で起きた）。
inline constexpr float SafeLeast = 5 * RadiansPerDegree, SafeMost = 120 * RadiansPerDegree;
constexpr bool Safe(float angle) { return angle >= SafeLeast && angle <= SafeMost; } // 数でない値も偽になる
inline constexpr int DefaultAngle = 40; // spec/menu.toml の dev.view.angle の default と同じ数（試験で比べる）

class LensKeeper {
  public:
    // camera: 今の場面のカメラ（無ければ 0）。original: その場面の元の画角。true なら out を書く。
    // カメラは場面ごとに作り直され、元の画角で始まる。書いた値が残っているかを見て、違えば書き直す。
    bool Next(std::uintptr_t camera, const Lens &now, float original, bool want, float target, Lens &out) {
        if (!camera) { camera_ = 0; return false; }
        if (!Safe(want ? target : original)) return false; // 危ない値は、替える時も戻す時も書かない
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
// 元の画角の時に映る幅を 1 とした、映る幅。狭くする時は 1（範囲は元のまま）。
inline float WidthOf(float angle, float original) {
    if (!Safe(angle) || !Safe(original)) return 1;
    return std::max(1.0f, std::tan(angle / 2) / std::tan(original / 2));
}
// 地形とマスの物を描く範囲の倍率。映る幅まで少しずつ広げ、描画の命令の置き場が埋まりそうになったら縮める。
// 置き場があふれると、ゲームは確かめずに書き、GPU が止まる。
class Reach {
  public:
    static constexpr float Most = 2.5f, Grow = 0.02f, Shrink = 0.1f;
    static constexpr std::uint32_t High = 80, Low = 65; // 置き場の何 % で縮めるか・広げてよいか
    static constexpr unsigned Settle = 30;              // 縮めた後、物が消えて量が減るまで待つフレーム
    void Restart() { *this = Reach{}; }                 // 場面が変わった・OFF にした
    float Now() const { return now_; }
    bool Held() const { return held_; } // 量が多くて、映る幅まで広げられずにいる
    float Step(float want, std::uint32_t used, std::uint32_t room) {
        want = std::clamp(want, 1.0f, Most);
        if (wait_) --wait_;
        const auto percent = room ? std::uint64_t(used) * 100 / room : 100;
        if (percent >= High && !wait_ && now_ > 1) {
            now_ = std::max(1.0f, now_ - Shrink);
            top_ = now_; // この場面では、もうここより広げない
            wait_ = Settle;
        }
        const float to = std::min(want, top_);
        if (now_ > to) now_ = to;
        else if (percent < Low && !wait_) now_ = std::min(to, now_ + Grow);
        held_ = now_ < want && (percent >= Low || top_ < want);
        return now_;
    }

  private:
    float now_ = 1, top_ = Most;
    bool held_ = false;
    unsigned wait_ = 0;
};
} // namespace gohan::game::field_view
