#include "game/player_anim.hpp"
#ifdef GOHAN_DEV
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include <CTRPluginFramework.hpp>

namespace gohan::game::player_anim {
namespace {
using Address = std::uintptr_t;
// 体のアニメの再生の入口。手の道具は、この後で体の番号・速さ・コマに合わせて始まるので、ここで変えれば両方そろう。
constexpr Address Play = 0x001CEA60, Names = 0x0085FFB4;
constexpr unsigned NameStride = 16, BodyModel = 0x1B4, Playing = 0x70, Restart = 8; // Restart: 同じ番号でも始め直す旗
History history;
Rules rules;
bool wired = false, quick = false;

const Rule *Match(std::uint16_t id) {
    if (quick) for (const auto &rule : QuickTools) if (rule.id == id) return &rule;
    return rules.Find(id);
}
__attribute__((noinline)) int OnPlay(Address model, unsigned id, unsigned kind, unsigned flags, unsigned last, float start, float rate, float a, float b, float c) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    const auto actor = reinterpret_cast<Address>(player::LocalActor());
    const bool own = actor && model == actor + BodyModel && id < Count;
    const bool begins = own && (*reinterpret_cast<const std::uint16_t *>(model + Playing) != id || (flags & Restart));
    if (own) if (const auto *rule = Match(std::uint16_t(id))) {
        rate *= rule->rate;
        if (begins && rule->start >= 0 && start == 0) start = rule->start;
    }
    const int result = hook.OriginalFunction<int>(model, id, kind, flags, last, start, rate, a, b, c);
    if (begins && result) history.Add(std::uint16_t(id));
    return result;
}
const HookSpec hooks[] = {{{Play, 32, 0xE7497FA1}, reinterpret_cast<Address>(OnPlay), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

Result Wire() {
    const auto result = batch.Wire();
    wired = result == Result::Ok;
    return result;
}
void Shutdown() { batch.Shutdown(); wired = quick = false; rules.Clear(); }
const History &Recent() { return history; }
const char *Name(std::uint16_t id) {
    if (!wired || id >= Count) return "";
    const auto *name = *reinterpret_cast<const char *const *>(Names + NameStride * id);
    return name ? name : "";
}
const Rule *Find(std::uint16_t id) { return rules.Find(id); }
bool Set(const Rule &rule) { return wired && rules.Set(rule); }
bool Remove(std::uint16_t id) { return rules.Remove(id); }
void Clear() { rules.Clear(); }
std::size_t Size() { return rules.Size(); }
void QuickToolsOn(bool on) { quick = wired && on; }
bool QuickToolsActive() { return quick; }
} // namespace gohan::game::player_anim
#endif
