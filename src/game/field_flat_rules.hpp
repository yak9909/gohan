#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>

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
// Unroll の逆。平らに開いた点を、丸みに沿って置き直す。
inline void Roll(const Curve &c, float *position, float *normal, float *tangent) {
    const float angle = position[2] * c.degrees / 57.29578f, r = position[1] + c.radius, cosine = std::cos(angle), sine = std::sin(angle);
    position[1] = cosine * r;
    position[2] = sine * r;
    for (float *v : {normal, tangent}) {
        if (!v) continue;
        const float y = v[1] * cosine - v[2] * sine;
        v[2] = v[2] * cosine + v[1] * sine;
        v[1] = y;
    }
}

// 物の置き方（3 行 4 列。4 列目が位置）を、丸い形と平らな形の間で直す。
struct Matrix { float v[12]; };
inline float AngleOf(const Curve &c, float depth) { return depth * c.degrees / 57.29578f; }
// 向きだけを、左右の軸で回す。
inline Matrix Turn(Matrix m, float angle) {
    const float cosine = std::cos(angle), sine = std::sin(angle);
    for (unsigned i = 0; i < 3; ++i) {
        const float y = m.v[4 + i], z = m.v[8 + i];
        m.v[4 + i] = cosine * y - sine * z;
        m.v[8 + i] = sine * y + cosine * z;
    }
    return m;
}
inline Matrix Bent(const Curve &c, const Matrix &flat) {
    const float angle = AngleOf(c, flat.v[11]), r = flat.v[7] + c.radius;
    Matrix m = Turn(flat, angle);
    m.v[7] = std::cos(angle) * r;
    m.v[11] = std::sin(angle) * r;
    return m;
}
// near: だいたいの奥行き。村は 6 行で 1 周するので、角度だけでは、北の端と南の端の区別が付かない。
inline Matrix Straight(const Curve &c, const Matrix &bent, float near) {
    constexpr float Turned = 6.2831853f;
    float angle = std::atan2(bent.v[11], bent.v[7]);
    angle += std::round((AngleOf(c, near) - angle) / Turned) * Turned;
    Matrix m = Turn(bent, -angle);
    m.v[7] = std::hypot(bent.v[7], bent.v[11]) - c.radius;
    m.v[11] = angle * 57.29578f / c.degrees;
    return m;
}
// 丸みに乗った形の橋: 丸い時は回すだけ、平らな時は奥行きへ置くだけ。
inline Matrix BridgeMatrix(const Curve &c, float x, float z, bool flat) {
    const Matrix m{{1, 0, 0, x, 0, 1, 0, 0, 0, 0, 1, 0}};
    if (!flat) return Turn(m, AngleOf(c, z));
    Matrix out = m;
    out.v[11] = z;
    return out;
}
// 影を描く命令の初めに入っている行列。GPU の並び（1 行を後ろから）で入っている。形が違えば触らない。
class ShadowMatrix {
  public:
    explicit ShadowMatrix(std::span<std::uint32_t> commands) : words_(commands) {}
    bool Read(Matrix &out) const {
        if (!Known()) return false;
        for (unsigned i = 0; i < 12; ++i) std::memcpy(&out.v[i], &words_[Place(i)], 4);
        return true;
    }
    bool Write(const Matrix &m) {
        if (!Known()) return false;
        for (unsigned i = 0; i < 12; ++i) std::memcpy(&words_[Place(i)], &m.v[i], 4);
        return true;
    }

  private:
    // 0: 書く先の番号、1: 番号の見出し、2: 最初の値、3: 12 個の値の見出し、4〜14: 残りの値
    bool Known() const { return words_.size() >= 15 && words_[1] == 0x000F02C0 && words_[3] == 0x00BF02C1; }
    static unsigned Place(unsigned i) { const unsigned k = i / 4 * 4 + 3 - i % 4; return k ? k + 3 : 2; }
    std::span<std::uint32_t> words_;
};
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
        return Done() ? 0 : Rewrite(curve, Unroll);
    }
    // 開いた物を、元の丸い形に戻す。開いた印の無い物は触らない。
    unsigned Bend(const Curve &curve) { return size_ >= HeaderBytes && Done() ? Rewrite(curve, Roll) : 0; }
    std::uint32_t Size() const { return size_; }
    // 頂点の束ごとに、each(ファイルの中の位置, バイト数, 描くのに使う写しの番地)。Flatten か Bend がうまくいった後に使う。
    template <class Each> void EachStream(Each each) const {
        for (std::uint32_t at = HeaderBytes; Inside(at, 0x30); at += 4) {
            if (Word(at) != StreamType || Word(at + 4) != StreamUsage || Word(at + 8) != StreamFlags) continue;
            each(Follow(at + 0x18), Word(at + 0x14), Word(at + 0x1C));
            at += 0x2C;
        }
    }

  private:
    using Move = void (*)(const Curve &, float *, float *, float *);
    unsigned Rewrite(const Curve &curve, Move move) {
        if (!Usable(curve) || size_ < HeaderBytes || Word(0) != 0x58464743 || Word(FileSize) > size_) return 0; // "CGFX"
        size_ = Word(FileSize) & ~3u;
        if (!Walk([](std::uint8_t *, const Layout &) {})) return 0;
        const unsigned count = Walk([&](std::uint8_t *vertex, const Layout &l) {
            float p[3], n[3], t[3];
            std::memcpy(p, vertex, 12);
            if (l.normal) std::memcpy(n, vertex + l.normal, 12);
            if (l.tangent) std::memcpy(t, vertex + l.tangent, 12);
            move(curve, p, l.normal ? n : nullptr, l.tangent ? t : nullptr);
            std::memcpy(vertex, p, 12);
            if (l.normal) std::memcpy(vertex + l.normal, n, 12);
            if (l.tangent) std::memcpy(vertex + l.tangent, t, 12);
        });
        const std::uint32_t mark = Word(Revision) ^ Mark;
        std::memcpy(data_ + Revision, &mark, 4);
        return count;
    }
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
