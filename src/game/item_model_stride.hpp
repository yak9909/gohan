#pragma once
#include "game/item_model_check.hpp"

// 頂点の刻み（1 頂点の大きさ）が中身に合わないモデルを、使える形の写しにする。合わないと、描く時に GPU が止まる。市販の道具で作ったモデルにある。
// 頂点の値は変えず、1 頂点ごとに末尾へ 0 を足すか、余りを詰めて、ファイルの後ろに置き直す。
namespace gohan::game::item_model {
namespace stride {
constexpr std::size_t Align = 16;
constexpr std::size_t Up(std::size_t v, std::size_t to) { return (v + to - 1) / to * to; }
struct Plan { std::size_t source = 0, bytes = 0; unsigned from = 0, to = 0, count = 0; };
// 直せる頂点の並びなら true。検査の前の中身なので、何も信じない。
inline bool Read(const Cgfx &f, std::size_t stream, Plan &out) {
    if (!f.Fits(stream, 0x34) || f.Word(stream) != 0x40000002) return false;
    const auto shape = ReadVertex(f, stream);
    out.to = shape.stride;
    out.from = f.Word(stream + 36);
    if (!out.to || !out.from || out.from > 255 || out.from == out.to || out.from < shape.end) return false;
    out.source = f.Follow(stream + 24);
    out.count = f.Word(stream + 20) / out.from;
    if (out.to > 255 || !out.source || !out.count || !f.Fits(out.source, std::size_t(out.count) * out.from)) return false;
    out.bytes = std::size_t(out.count) * out.to;
    return true;
}
template <class Use> void EachStream(const Cgfx &f, Use use) {
    if (!f.Magic(0, "CGFX")) return;
    const auto models = f.Dict(0x1C);
    for (unsigned n = 0; models.ok && n < models.count; ++n) {
        const auto model = f.Value(models, n);
        const unsigned shapes = model ? f.Word(model + 196) : 0;
        const auto list = shapes && shapes <= MaxMeshes ? f.Follow(model + 200) : 0;
        for (unsigned i = 0; list && i < shapes; ++i) {
            const auto shape = f.Follow(list + 4 * i);
            const unsigned streams = shape ? f.Word(shape + 56) : 0;
            const auto stream_list = streams && streams <= 16 ? f.Follow(shape + 60) : 0;
            for (unsigned k = 0; stream_list && k < streams; ++k)
                if (const auto stream = f.Follow(stream_list + 4 * k)) use(stream);
        }
    }
}
} // namespace stride
// 直した写しに要る大きさ。直す物が無ければ 0。
inline std::size_t StraightSize(const std::uint8_t *data, std::size_t size) {
    const Cgfx f(data, size);
    std::size_t total = 0;
    stride::EachStream(f, [&](std::size_t stream) {
        if (stride::Plan p; stride::Read(f, stream, p)) total += p.bytes + stride::Align;
    });
    return total ? size + total + stride::Align : 0;
}
// out（room バイト）に、直した写しを作る。戻り値は使った大きさ（0 = 入らない）。
inline std::size_t Straighten(const std::uint8_t *data, std::size_t size, std::uint8_t *out, std::size_t room) {
    if (!data || !out || room < size) return 0;
    std::memcpy(out, data, size);
    std::memset(out + size, 0, room - size);
    const auto put = [&](std::size_t at, std::size_t v) { const auto word = std::uint32_t(v); std::memcpy(out + at, &word, 4); };
    std::size_t end = size;
    bool ok = true;
    const Cgfx f(out, size); // 直した並びは次から対象にならないので、2 か所から使われていても 1 回だけ直る
    stride::EachStream(f, [&](std::size_t stream) {
        stride::Plan p;
        if (!ok || !stride::Read(f, stream, p)) return;
        const auto to = stride::Up(end, stride::Align);
        if (to > room || p.bytes > room - to) { ok = false; return; }
        for (unsigned v = 0; v < p.count; ++v) std::memcpy(out + to + std::size_t(v) * p.to, data + p.source + std::size_t(v) * p.from, std::min(p.from, p.to));
        put(stream + 20, p.bytes);
        put(stream + 24, to - (stream + 24));
        put(stream + 36, p.to);
        end = to + p.bytes;
    });
    if (!ok) return 0;
    end = std::min(stride::Up(end, stride::Align), room);
    // 後ろに足した分を、ファイルと、最後の節（画像と頂点の中身）の長さに入れる。
    const auto last = 0x14 + std::size_t(f.Word(0x18));
    if (f.Magic(last, "IMAG") && f.Fits(last, 8)) put(last + 4, end - last);
    put(0x0C, end);
    return end;
}
} // namespace gohan::game::item_model
