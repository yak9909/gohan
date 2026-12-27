#pragma once
#include <cstdint>

// 粒の組 1 つを描く命令が、多くて何バイトになるか。ゲームに触れない。PC で試験する。
namespace gohan::game::particle_guard {
struct Emitter {
    unsigned particles = 0; // 今ある粒（子の粒も）
    bool emitting = false;  // このフレームに粒を足すかもしれない
    bool two = false;       // 粒と子の粒を、別の描き方で続けて描く種類
};
// 前の組と描き方が違うと、シェーダーを丸ごと送り直す（実測 7,936 バイト）。ゲームは、これを 384 バイトと見積もっている。
constexpr std::uint32_t PerShader = 0x2800, PerParticle = 0xC0, MostAdded = 64;
constexpr std::uint32_t Tail = 0x400;    // 組を全部書いた後の、締めの命令
constexpr std::uint32_t Ribbon = 0x4000; // 帯の粒がある時に、その後に書く分
constexpr std::uint32_t Need(const Emitter &one) {
    return PerShader * (one.two ? 2 : 1) + PerParticle * (one.particles + (one.emitting ? MostAdded : 0));
}
// 置き場の残りが left の時に、この組を書いてよいか。
constexpr bool Fits(std::uint32_t left, const Emitter &one, bool ribbon) { return left >= Need(one) + Tail + (ribbon ? Ribbon : 0); }
} // namespace gohan::game::particle_guard
