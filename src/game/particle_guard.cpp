#include "game/particle_guard.hpp"
#include "core/trace.hpp"
#include "game/hook_batch.hpp"
#include "game/particle_guard_rules.hpp"
#include <CTRPluginFramework.hpp>
#include <cstdint>

namespace gohan::game::particle_guard {
namespace {
using Address = std::uintptr_t;
template <class T = std::uint32_t> T &At(Address base, Address offset = 0) { return *reinterpret_cast<T *>(base + offset); }
// BuildCommands: 粒を描く係が、1 フレーム分の命令を自分の置き場に書く。DrawGroup: その中で、組を順に書く。
constexpr Address BuildCommands = 0x0032EB2C, DrawGroup = 0x0054F668;
// 描く係の中: 置き場の大きさ・番地。
constexpr unsigned OwnerBytes = 44, OwnerBuffer = 48;
// 粒の仕組みの中: 種類ごとの組の先頭、帯の先頭、描いた数（組・帯の組・粒・帯の粒）。
constexpr unsigned Groups = 32, Ribbons = 1068, DrawnGroups = 2136, DrawnRibbonGroups = 2140, DrawnParticles = 2144, DrawnRibbonParticles = 2148;
// 組の中: 経った時間・持ち主・描く物・設定・次の組・粒と子の粒の先頭。
constexpr unsigned Age = 0, Set = 12, Next = 160, Renderer = 164, Settings = 168, Particles = 172, Children = 176;
constexpr unsigned SetStart = 448, SetHidden = 462, SettingsKind = 0, SettingsEnd = 116, ParticleNext = 284;
constexpr int KindTwo = 1, KindRibbon = 2;
constexpr unsigned MostParticles = 512; // 粒の全部の数。つながりが壊れていても、ここで止める
Address owner = 0;
unsigned quiet = 0; // 記録を続けて残さないための残り

unsigned Count(Address particle) {
    unsigned n = 0;
    for (; particle && n < MostParticles; particle = At(particle, ParticleNext)) ++n;
    return n;
}
Emitter Look(Address one) {
    const auto settings = At(one, Settings);
    const int age = At<int>(one, Age) - At<int>(At(one, Set), SetStart);
    return {Count(At(one, Particles)) + Count(At(one, Children)), At<int>(settings, SettingsEnd) > age, At<int>(settings, SettingsKind) == KindTwo};
}
__attribute__((noinline)) int OnBuild(Address self) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    owner = self;
    const int result = context.OriginalFunction<int>(self);
    owner = 0;
    return result;
}
// ゲームの処理と同じ順に、組を書く。違うのは、残りを確かめる事だけ。
__attribute__((noinline)) Address OnDrawGroup(Address system, Address cursor, unsigned group, unsigned spare) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const Address begin = owner ? At(owner, OwnerBuffer) : 0, end = begin ? begin + At(owner, OwnerBytes) : 0;
    if (!begin || cursor < begin || cursor > end) return context.OriginalFunction<Address>(system, cursor, group, spare);
    const bool ribbon = At(system, Ribbons + 4 * group) != 0;
    unsigned waited = 0;
    for (Address one = At(system, Groups + 4 * group); one; one = At(one, Next)) {
        if (!At<std::uint8_t>(At(one, Set), SetHidden)) {
            if (Fits(cursor < end ? std::uint32_t(end - cursor) : 0, Look(one), ribbon)) {
                std::uint32_t drawn = 0;
                const Address renderer = At(one, Renderer);
                cursor = reinterpret_cast<Address (*)(Address, Address, Address, std::uint32_t *)>(At(At(renderer)))(renderer, cursor, one, &drawn);
                const bool ribbons = At<int>(At(one, Settings), SettingsKind) == KindRibbon;
                At(system, ribbons ? DrawnRibbonParticles : DrawnParticles) += drawn;
                if (ribbons) ++At(system, DrawnRibbonGroups);
            } else ++waited;
        }
        ++At(system, DrawnGroups);
    }
    if (quiet) --quiet;
    if (waited && !quiet) {
        core::trace::Mark("粒を待たせた", group << 16 | waited, std::uint32_t(cursor - begin));
        quiet = 120;
    }
    return cursor;
}
const HookSpec hooks[] = {{{BuildCommands, 32, 0x87A20020}, reinterpret_cast<Address>(OnBuild), HookKind::Mitm},
                          {{DrawGroup, 32, 0x005D4F32}, reinterpret_cast<Address>(OnDrawGroup), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

bool Wire() { return batch.Wire() == Result::Ok; }
void Shutdown() { batch.Shutdown(); }
} // namespace gohan::game::particle_guard
