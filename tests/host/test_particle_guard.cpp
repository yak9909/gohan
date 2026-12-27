// 粒の演出の命令が、置き場をはみ出さない事。
#include "game/particle_guard_rules.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace gohan::game::particle_guard;

int main() {
    // 描き方が交互に替わる組がいくつ並んでも、実際に書く量（シェーダー 7,936 と、粒 1 つ 112〜192）では、はみ出さない。
    constexpr std::uint32_t Room[] = {0x1A800, 0x13800}; // ふつうの係、足跡の係
    for (const auto room : Room) for (const unsigned particles : {0u, 5u, 40u, 512u}) for (const bool emitting : {false, true}) {
        std::uint32_t used = 0xA40;
        unsigned drawn = 0;
        const Emitter one{particles, emitting, false};
        for (int i = 0; i < 128; ++i) {
            if (!Fits(room - used, one, false)) continue;
            used += 7936 + 0x400 + 192 * (particles + (emitting ? MostAdded : 0));
            ++drawn;
        }
        assert(used + Tail <= room);
        if (particles <= 5 && !emitting) assert(drawn >= 7); // 待たせ過ぎない（粒を毎回 64 も足す組は、実際には続かない）
    }
    assert(!Fits(0, {}, false) && Fits(PerShader + Tail, {}, false) && !Fits(PerShader + Tail, {}, true));
    assert(Need({10, false, true}) == 2 * PerShader + 10 * PerParticle);
    std::puts("particle guard: ok");
}
