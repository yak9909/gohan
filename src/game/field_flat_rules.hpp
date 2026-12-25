#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>

// 丸く曲げて作ってある地面のモデルを、平らに開く。ゲームに触らず、PC で試験する。
namespace gohan::game::field_flat {
// 丸みの元: 半径と、奥行き 1 あたりの角度（度）。場所（村・商店街）ごとに違う。
struct Curve { float radius, degrees; };
constexpr bool Usable(const Curve &c) { return c.radius > 1 && c.radius < 10000 && c.degrees > 0.001f && c.degrees < 10; }

// 点 (y, z) は、中心から (半径 + 高さ) の所に、奥行きの分だけ回して置いてある。高さと奥行きへ戻し、向きも同じだけ戻す。
inline void Unroll(const Curve &c, float *position, float *normal, float *tangent) {
    const float y = position[1], z = position[2], r = std::sqrt(y * y + z * z);
    if (r < 1) return;
    const float cosine = y / r, sine = z / r;
    position[1] = r - c.radius;
    position[2] = std::atan2(z, y) * 57.29578f / c.degrees;
    for (float *v : {normal, tangent}) {
        if (!v) continue;
        const float up = v[1] * cosine + v[2] * sine;
        v[2] = v[2] * cosine - v[1] * sine;
        v[1] = up;
    }
}
// 3D モデルのファイル（読んだまま、組み立てる前）の頂点を全部開く。返り値は開いた頂点の数。
// 1 度開いた物には印を付け、2 度目は触らない。知らない形の物が 1 つでもあれば、何も変えない。
class Sheet {
  public:
    Sheet(std::uint8_t *data, std::uint32_t size) : data_(data), size_(size) {}
    // 全部の頂点が、丸みの半径より外にあるか。橋だけは、モデルが村の丸みに乗った高さで作ってある（普通の建物は 0 から始まる）。
    bool OnShell(const Curve &curve) {
        if (!Usable(curve) || size_ < HeaderBytes || Word(0) != 0x58464743 || Word(FileSize) > size_ || Done()) return false;
        bool on = true;
        const unsigned count = Walk([&](std::uint8_t *vertex, const Layout &) {
            float p[3];
            std::memcpy(p, vertex, 12);
            on = on && p[1] > 0 && p[1] * p[1] + p[2] * p[2] > curve.radius * curve.radius;
        });
        return count && on;
    }
    bool Done() const { return size_ >= HeaderBytes && (Word(Revision) & Mark); }
    unsigned Flatten(const Curve &curve) {
        if (!Usable(curve) || size_ < HeaderBytes || Word(0) != 0x58464743 || Word(FileSize) > size_ || Done()) return 0; // "CGFX"
        size_ = Word(FileSize) & ~3u;
        if (!Walk([](std::uint8_t *, const Layout &) {})) return 0;
        const unsigned count = Walk([&](std::uint8_t *vertex, const Layout &l) {
            float p[3], n[3], t[3];
            std::memcpy(p, vertex, 12);
            if (l.normal) std::memcpy(n, vertex + l.normal, 12);
            if (l.tangent) std::memcpy(t, vertex + l.tangent, 12);
            Unroll(curve, p, l.normal ? n : nullptr, l.tangent ? t : nullptr);
            std::memcpy(vertex, p, 12);
            if (l.normal) std::memcpy(vertex + l.normal, n, 12);
            if (l.tangent) std::memcpy(vertex + l.tangent, t, 12);
        });
        const std::uint32_t mark = Word(Revision) | Mark;
        std::memcpy(data_ + Revision, &mark, 4);
        return count;
    }

  private:
    static constexpr std::uint32_t HeaderBytes = 0x14, Revision = 8, FileSize = 12, Mark = 0x80000000;
    static constexpr std::uint32_t StreamType = 0x40000002, StreamUsage = 21, StreamFlags = 2, PartType = 0x40000001, Real = 0x1406;
    struct Layout { std::uint32_t normal = 0, tangent = 0; };
    std::uint32_t Word(std::uint32_t at) const { std::uint32_t v; std::memcpy(&v, data_ + at, 4); return v; }
    bool Inside(std::uint32_t at, std::uint32_t bytes) const { return at <= size_ && bytes <= size_ - at; }
    // 自分の場所からの差で書いた参照
    std::uint32_t Follow(std::uint32_t at) const { return at + Word(at); }
    // 頂点の束の見出しを探して回る。形が合わない束があれば 0。
    template <class Each> unsigned Walk(Each each) {
        unsigned count = 0;
        for (std::uint32_t at = HeaderBytes; Inside(at, 0x30); at += 4) {
            if (Word(at) != StreamType || Word(at + 4) != StreamUsage || Word(at + 8) != StreamFlags) continue;
            const std::uint32_t bytes = Word(at + 0x14), raw = Follow(at + 0x18), stride = Word(at + 0x24), parts = Word(at + 0x28), list = Follow(at + 0x2C);
            if (stride < 12 || stride > 64 || stride % 4 || !parts || parts > 12 || !bytes || bytes % stride || raw % 4 || !Inside(raw, bytes) || !Inside(list, parts * 4)) return 0;
            Layout layout;
            bool position = false;
            for (std::uint32_t i = 0; i < parts; ++i) {
                const std::uint32_t part = Follow(list + i * 4);
                if (!Inside(part, 0x34) || Word(part) != PartType) return 0;
                const std::uint32_t usage = Word(part + 4), offset = Word(part + 0x30);
                if (usage > 2) continue; // 位置・法線・接線のほかは、曲がりと関係ない
                float scale;
                std::memcpy(&scale, data_ + part + 0x2C, 4);
                if (Word(part + 0x24) != Real || Word(part + 0x28) != 3 || scale != 1.0f || offset % 4 || offset > stride - 12) return 0;
                if (usage == 0) { if (offset) return 0; position = true; }
                else (usage == 1 ? layout.normal : layout.tangent) = offset;
            }
            if (!position) return 0;
            for (std::uint32_t v = 0; v < bytes; v += stride, ++count) each(data_ + raw + v, layout);
            at += 0x2C;
        }
        return count;
    }
    std::uint8_t *data_;
    std::uint32_t size_;
};
} // namespace gohan::game::field_flat
