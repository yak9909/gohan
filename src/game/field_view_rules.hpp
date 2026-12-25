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
// 見せたい所へ寄る間だけ、画角を少しずつ替える。最後は、ぴったりの値にする。
class Zoom {
  public:
    static constexpr float Share = 0.2f, Close = 0.2f * RadiansPerDegree;
    void Clear() { angle_ = 0; }
    // rest: 何もしない時の画角。look: 見せたい画角（0 なら無し）。返り値が 0 なら、替えなくてよい。
    float Step(float rest, float look) {
        if (!Safe(rest)) { angle_ = 0; return 0; }
        const float goal = look ? std::max(rest, look) : rest;
        if (!angle_) { if (goal == rest) return 0; angle_ = rest; }
        angle_ += (goal - angle_) * Share;
        if (std::fabs(goal - angle_) < Close) angle_ = goal;
        if (angle_ != rest) return angle_;
        angle_ = 0;
        return 0;
    }

  private:
    float angle_ = 0;
};
// 元の画角の時に映る幅を 1 とした、映る幅。狭くする時は 1（範囲は元のまま）。
inline float WidthOf(float angle, float original) {
    if (!Safe(angle) || !Safe(original)) return 1;
    return std::max(1.0f, std::tan(angle / 2) / std::tan(original / 2));
}
// 斜めに見下ろすので、画角を広げると、左右・奥・手前に要る広さは別々に増える。同じ倍率で広げると、手前が足りず、奥が余る。
// そこで、今のカメラから、地面のどこまでが画面に入るかを計算する。長さはゲームの単位（1 マス 32）で、見ている所から測る。
struct View {
    float ground = 0;                     // 足元の高さ
    float at_y = 0, eye_y = 0, eye_z = 0; // 見ている所と目の高さ、目が手前に離れている長さ
    float radius = 0, degrees = 0;        // 丸みの半径と、奥行き 1 あたりの角度。平らなら 0
};
struct Cover { float side = 0, back = 0, front = 0, near_side = 0; }; // near_side: 一番手前の所での左右
inline constexpr float Tile = 32, Farthest = 60 * Tile;
// tall: 木や置いた物の高さまで入れる。limit: 奥はここまで（近い所だけを、欠けなく出す時に使う）。
inline Cover CoverOf(const View &view, float angle, float aspect, bool tall = true, float limit = Farthest) {
    constexpr float Step = 16, Far = 1750;
    constexpr float Heights[] = {0, 64};
    Cover out;
    if (!Safe(angle)) return out;
    struct Point { float y, z; };
    const bool round = view.radius > 1 && view.degrees > 0;
    const auto place = [&](float y, float z) {
        if (!round) return Point{y, z};
        const float a = z * view.degrees * RadiansPerDegree;
        return Point{std::cos(a) * (view.radius + y), std::sin(a) * (view.radius + y)};
    };
    const Point eye = place(view.eye_y, view.eye_z), at = place(view.at_y, 0);
    Point forward{at.y - eye.y, at.z - eye.z};
    const float length = std::sqrt(forward.y * forward.y + forward.z * forward.z);
    if (!(length > 1)) return out;
    forward = {forward.y / length, forward.z / length};
    const float slope = std::tan(angle / 2);
    // 丸い地面の地平線: 目から地平線までと、地平線からその高さの物の頭までの角。元のカメラで計算すると、ゲームの元の範囲と合う。
    const float eye_height = view.radius + view.eye_y, floor = view.radius + view.ground;
    if (round && eye_height <= floor) return out;
    const float eye_angle = view.eye_z * view.degrees * RadiansPerDegree, horizon = round ? std::acos(floor / eye_height) : 0;
    float nearest = -Farthest;
    for (const float height : Heights) for (float z = -std::min(limit, Farthest); z <= Farthest; z += Step) {
        if (height && !tall) break;
        if (round && std::fabs(z * view.degrees * RadiansPerDegree - eye_angle) > horizon + std::acos(floor / (floor + height))) continue;
        const Point p = place(view.ground + height, z);
        const Point ray{p.y - eye.y, p.z - eye.z};
        const float depth = ray.y * forward.y + ray.z * forward.z, up = ray.z * forward.y - ray.y * forward.z;
        if (depth < 1 || depth > Far || std::fabs(up) > slope * depth) continue;
        const float side = slope * aspect * depth;
        out.side = std::max(out.side, side);
        out.back = std::max(out.back, -z);
        out.front = std::max(out.front, z);
        if (z > nearest) { nearest = z; out.near_side = side; }
    }
    return out;
}
// ゲームの元の範囲。cut: 一番手前の列で左右を狭めるマス数。
struct Range { float side, back, front, cut; };
inline constexpr Range Things{8.15f * Tile, 13.8f * Tile, 1.9f * Tile, 4.5f}, Land{7 * Tile, 8 * Tile, 3 * Tile, 0};
// 元の範囲に足す分。画面に入る所に、少しの余裕を付けて、足りない分だけ。
struct Extra { float left = 0, right = 0, back = 0, front = 0, cut = 0; };
inline Extra ExtraOf(const View &view, float angle, float yaw, float aspect, const Range &range, float limit = Farthest) {
    constexpr float Margin = 1.5f * Tile, Straight = 0.02f;
    const Cover cover = CoverOf(view, angle, aspect, range.cut > 0, limit);
    if (!(cover.side > 0)) return {}; // カメラの値がおかしい
    const auto more = [](float need, float have) { return std::clamp(need + 1.5f * Tile - have, 0.0f, Farthest); };
    if (std::fabs(yaw) < Straight) {
        const float side = more(cover.side, range.side);
        const float cut = std::max(0.0f, (range.side + side - cover.near_side - Margin) / Tile);
        return {side, side, more(cover.back, range.back), more(cover.front, range.front), std::min(cut, range.cut + side / Tile) - range.cut};
    }
    // 回した時は、台形の 4 つの角を回して、それを囲む四角にする。手前で狭める形は使えない。
    const float s = std::sin(yaw), c = std::cos(yaw);
    float left = 0, right = 0, back = 0, front = 0;
    const float corners[4][2] = {{cover.near_side, cover.front}, {-cover.near_side, cover.front}, {cover.side, -cover.back}, {-cover.side, -cover.back}};
    for (const auto &corner : corners) {
        const float x = corner[0] * c + corner[1] * s, z = corner[1] * c - corner[0] * s;
        left = std::max(left, -x); right = std::max(right, x);
        back = std::max(back, -z); front = std::max(front, z);
    }
    return {more(left, range.side), more(right, range.side), more(back, range.back), more(front, range.front), -range.cut};
}
// 奥をどこまで出すか。now は Reach の値（1〜2）。左右と手前は、出す所までを欠けなく覆うように、上で計算し直す。
inline float LimitOf(float now, const Range &range) { return range.back + (now - 1) * (Farthest - range.back); }
inline float WantOf(float back, const Range &range) { return 1 + std::clamp((back - range.back) / (Farthest - range.back), 0.0f, 1.0f); }
// 奥をどこまで出すか（1 = 元の範囲、2 = いちばん遠く）。少しずつ伸ばし、置き場が埋まりそうになったら、奥から縮める。
// 描画の命令の置き場があふれると、ゲームは確かめずに書き、GPU が止まる。物の置き場が尽きると、足元の物も出なくなる。
class Reach {
  public:
    static constexpr float Most = 2, Grow = 0.02f, Shrink = 0.05f, Relax = 0.002f;
    static constexpr std::uint32_t High = 80, Low = 65, Spare = 50; // 置き場の何 % で縮めるか・伸ばしてよいか・上限を緩めるか
    static constexpr unsigned Settle = 30;              // 縮めた後、物が消えて量が減るまで待つフレーム
    void Restart() { *this = Reach{}; }                 // 場面が変わった・OFF にした
    float Now() const { return now_; }
    bool Held() const { return held_; } // 量が多くて、全部は広げられずにいる
    float Step(float want, std::uint32_t used, std::uint32_t room) {
        want = std::clamp(want, 1.0f, Most);
        if (wait_) --wait_;
        const auto percent = room ? std::uint64_t(used) * 100 / room : 100;
        if (percent >= High && !wait_ && now_ > 1) {
            now_ = std::max(1.0f, now_ - Shrink);
            top_ = now_; // 空くまでは、ここより伸ばさない
            wait_ = Settle;
        } else if (percent < Spare) top_ = std::min(Most, top_ + Relax);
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
