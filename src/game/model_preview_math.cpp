#include "game/model_preview.hpp"
#include "game/item_model_scale.hpp"
#include <algorithm>
#include <cmath>

namespace gohan::game::model_preview {
Bounds Measure(const std::uint8_t *data, std::size_t size) {
    const item_model::Cgfx f(data, size);
    const auto number = [&](std::size_t at) { const auto word = f.Word(at); float v; std::memcpy(&v, &word, 4); return v; };
    const auto model = f.Value(f.Dict(0x1C), 0);
    const unsigned count = model ? std::min(f.Word(model + 196), std::uint32_t(item_model::MaxMeshes)) : 0;
    const auto list = count ? f.Follow(model + 200) : 0;
    struct Ball { std::array<float, 3> centre; float radius; };
    Ball balls[item_model::MaxMeshes];
    unsigned n = 0;
    for (unsigned i = 0; list && i < count; ++i) {
        // 形ごとの、向きの付いた箱。中心は +4、3 辺の長さは +52。
        const auto shape = f.Follow(list + 4 * i), box = shape ? f.Follow(shape + 28) : 0;
        if (!box || f.Word(box) != 0x80000000 || !f.Fits(box, 64)) continue;
        Ball ball{{number(box + 4), number(box + 8), number(box + 12)}, 0};
        const float x = number(box + 52), y = number(box + 56), z = number(box + 60);
        ball.radius = std::sqrt(x * x + y * y + z * z) / 2;
        if (std::isfinite(ball.radius + ball.centre[0] + ball.centre[1] + ball.centre[2])) balls[n++] = ball;
    }
    Bounds out;
    if (n) for (unsigned axis = 0; axis < 3; ++axis) {
        float low = balls[0].centre[axis] - balls[0].radius, high = balls[0].centre[axis] + balls[0].radius;
        for (unsigned i = 1; i < n; ++i) {
            low = std::min(low, balls[i].centre[axis] - balls[i].radius);
            high = std::max(high, balls[i].centre[axis] + balls[i].radius);
        }
        out.centre[axis] = (low + high) / 2;
    }
    for (unsigned i = 0; i < n; ++i) {
        float far = 0;
        for (unsigned axis = 0; axis < 3; ++axis) far += (balls[i].centre[axis] - out.centre[axis]) * (balls[i].centre[axis] - out.centre[axis]);
        out.radius = std::max(out.radius, std::sqrt(far) + balls[i].radius);
    }
    // 見本では、モデル全体の拡大も効く。
    if (float scale[3]; model && item_model::ReadScale(f, model, scale)) {
        for (unsigned axis = 0; axis < 3; ++axis) out.centre[axis] *= scale[axis];
        out.radius *= std::max({scale[0], scale[1], scale[2]});
    }
    if (!(out.radius > 0.01f) || !std::isfinite(out.radius)) out = {{}, 20}; // 箱が無い物は、道具くらいの大きさとみなす
    return out;
}
std::array<float, 12> Turn(const Bounds &bounds, std::uint16_t angle) {
    // カタログのカメラは原点を距離 200・縦 22 度で見るので、縦に見えるのは原点から約 39 まで。下の名前の札をよけて収める。
    constexpr float Shown = 30;
    const float scale = Shown / bounds.radius, turn = float(angle) * 3.14159265f / 32768;
    const float c = std::cos(turn) * scale, s = std::sin(turn) * scale;
    const auto &o = bounds.centre;
    return {c, 0, s, -(c * o[0] + s * o[2]), 0, scale, 0, -scale * o[1], -s, 0, c, s * o[0] - c * o[2]};
}
} // namespace gohan::game::model_preview
