#pragma once
#include "game/item_model_check.hpp"
#include <cmath>
#include <vector>

// モデル全体の「拡大」を、頂点と骨へ移す。
// ゲームは、道具や帽子を体に付ける時、毎フレーム拡大を自分の値で上書きするので、ファイルの拡大は効かない（置いて見せる所では効く）。
// 整数の頂点は、値を変えずに倍率だけを上げる。値に掛けると、桁があふれて形が崩れる。
namespace gohan::game::item_model {
enum class ScaleResult { None, Moved, Uneven }; // 拡大が無い / 移した / 縦横で違うので移せない
constexpr std::size_t ModelScale = 0x30;
// model: モデルの位置。読めないか、おかしな値なら 1 とみなす。
inline bool ReadScale(const Cgfx &f, std::size_t model, float (&out)[3]) {
    bool ok = f.Fits(model + ModelScale, 12);
    for (unsigned i = 0; ok && i < 3; ++i) {
        const auto word = f.Word(model + ModelScale + 4 * i);
        std::memcpy(&out[i], &word, 4);
        ok = std::isfinite(out[i]) && out[i] >= 0.01f && out[i] <= 100;
    }
    if (!ok) out[0] = out[1] = out[2] = 1;
    return ok;
}
inline bool Near(float a, float b) { return std::fabs(a - b) <= 0.0001f * std::fabs(b); }
// 検査の前に使うので、読めない所は触らない。大きさは変わらない。
inline ScaleResult MoveScale(std::uint8_t *data, std::size_t size) {
    const Cgfx f(data, size);
    if (!data || !f.Magic(0, "CGFX")) return ScaleResult::None;
    auto result = ScaleResult::None;
    std::vector<std::size_t> done; // 2 か所から使われる物に、2 回掛けない
    const auto once = [&](std::size_t at) { if (std::find(done.begin(), done.end(), at) != done.end()) return false; done.push_back(at); return true; };
    const auto models = f.Dict(0x1C);
    for (unsigned n = 0; models.ok && n < models.count && n < 16; ++n) {
        const auto model = f.Value(models, n);
        float scale[3];
        if (!model || !ReadScale(f, model, scale) || (Near(scale[0], 1) && Near(scale[1], 1) && Near(scale[2], 1))) continue;
        if (!Near(scale[1], scale[0]) || !Near(scale[2], scale[0])) { result = ScaleResult::Uneven; continue; }
        const float k = scale[0];
        const auto times = [&](std::size_t at, unsigned count, unsigned step = 4) {
            for (unsigned i = 0; i < count; ++i) {
                float v;
                if (!f.Fits(at + step * i, 4)) return;
                std::memcpy(&v, data + at + step * i, 4);
                v *= k;
                std::memcpy(data + at + step * i, &v, 4);
            }
        };
        const unsigned shapes = std::min(f.Word(model + 196), std::uint32_t(MaxMeshes));
        const auto list = f.Follow(model + 200);
        for (unsigned i = 0; list && i < shapes; ++i) {
            const auto shape = f.Follow(list + 4 * i);
            if (!shape || !once(shape)) continue;
            times(shape + 32, 3); // 形ごとのずらし
            if (const auto box = f.Follow(shape + 28); box && f.Word(box) == 0x80000000 && once(box)) { times(box + 4, 3); times(box + 52, 3); }
            const unsigned streams = std::min(f.Word(shape + 56), std::uint32_t(16));
            const auto stream_list = f.Follow(shape + 60);
            for (unsigned s = 0; stream_list && s < streams; ++s) {
                const auto stream = f.Follow(stream_list + 4 * s);
                if (!stream || f.Word(stream) != 0x40000002) continue;
                const unsigned parts = std::min(f.Word(stream + 40), std::uint32_t(16)), stride = f.Word(stream + 36), bytes = f.Word(stream + 20);
                const auto part_list = f.Follow(stream + 44), vertices = f.Follow(stream + 24);
                for (unsigned q = 0; part_list && q < parts; ++q) {
                    const auto part = f.Follow(part_list + 4 * q);
                    if (!part || !f.Fits(part, 0x34) || f.Word(part + 4) != 0 || !once(part)) continue; // 用途 0 = 位置
                    if (f.Word(part + 36) != 5126) { times(part + 44, 1); continue; }
                    const auto offset = f.Word(part + 48);
                    if (!vertices || !stride || stride > 255 || offset + 12 > stride || !f.Fits(vertices, bytes)) continue;
                    for (unsigned v = 0; v < bytes / stride; ++v) times(vertices + std::size_t(v) * stride + offset, 3);
                }
            }
        }
        // 骨: 位置（+0x38）と、局所（+0x44）・世界の逆（+0xA4）の行列の移動の列。
        if (const auto skeleton = f.Word(model) == Cgfx::Skeletal ? f.Follow(model + 224) : 0; skeleton && once(skeleton)) {
            const auto bones = f.Dict(skeleton + 24);
            for (unsigned i = 0; bones.ok && i < bones.count && i < MaxBones; ++i) {
                const auto bone = f.Value(bones, i);
                if (!bone || !f.Fits(bone, 0xD4) || !once(bone)) continue;
                times(bone + 0x38, 3);
                times(bone + 0x44 + 12, 3, 16);
                times(bone + 0xA4 + 12, 3, 16);
            }
        }
        const float one = 1;
        for (unsigned i = 0; i < 3; ++i) std::memcpy(data + model + ModelScale + 4 * i, &one, 4);
        if (result == ScaleResult::None) result = ScaleResult::Moved;
    }
    return result;
}
} // namespace gohan::game::item_model
