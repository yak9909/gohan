#include "game/pretendo.hpp"
#include "core/signal.hpp"
#include "core/trace.hpp"
#include "game/hook_batch.hpp"
#include "game/pretendo_rules.hpp"
#include <CTRPluginFramework.hpp>
#include <cstddef>
#include <cstdint>

namespace gohan::game::pretendo {
namespace {
using Address = std::uintptr_t;
template <class T = std::uint32_t> T &At(Address base, Address offset = 0) { return *reinterpret_cast<T *>(base + offset); }

// 掲示板の書き込みを受け取る。置き場より長い物も、そのまま写してしまう。
constexpr Address ReceivePost = 0x001844B4;
// 相手（フレンド）の番号から部屋を探して入る。
constexpr Address JoinByOwner = 0x005129F4;
constexpr Address JoinById = 0x00513510, Search = 0x00510114, MakeCriteria = 0x0040A8F0, SetMost = 0x0040A038, SetLeast = 0x0040A058;
constexpr Address SessionList = 0x0044AD88, SessionManager = 0x0096EA7C;
constexpr unsigned WantedOwner = 32;            // 部屋の係の中
constexpr unsigned CriteriaBytes = 2592, CriteriaKind = 4, CriteriaCount = 12;
constexpr unsigned SessionId = 8, SessionOwner = 0x444;
constexpr unsigned ListCapacity = 28;           // 一覧の関数表の中
constexpr unsigned KindByAttributes = 2, MostPlayers = 4;
constexpr int NoSession = int(0x80000006);      // ゲームが、部屋が無い時に返す値
constexpr unsigned MostSessions = 18;

template <class R, class... Args> R Call(Address function, Args... args) { return reinterpret_cast<R (*)(Args...)>(function)(args...); }

constexpr std::uint32_t MovR1 = 0xE3A01000, MovR2 = 0xE3A02000;
const PatchWord words[] = {
    // ゲームのサーバーの番号 0x86201。Pretendo は、掲示板の守りがある物だけを 0x86202 で受け付ける。
    {0x0050E278, 0x00086202, 0x1A722D3F}, {0x00513508, 0x00086202, 0x1A722D3F}, {0x00514094, 0x00086202, 0x1A722D3F},
    // 自分で島の部屋を作る時の種類（3002）と、「募集中」の印を付け直す時の属性の番号・値。Pretendo の側に合わせる。
    {0x00513420, 33, 0x5FDE9E03}, {0x00513C38, MovR1 | 1, 0x006FBBCC}, {0x00513C3C, MovR2 | 0, 0x36B1F1B2},
    // 部屋の一覧に入る数。元は 1。
    {0x0051181C, MovR1 | MostSessions, 0x12DA1422},
};
PatchSet patch(NativePatchMemory(), words);

core::Signal blocked;
__attribute__((noinline)) void OnReceivePost(unsigned from, const void *post, std::uint32_t size) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const auto safe = SafePostBytes(size);
    if (safe != size) {
        blocked.Set();
        core::trace::Mark("長すぎる掲示板", from, size);
    }
    context.OriginalFunction<void>(from, post, safe);
}

// 今の一覧に入る数。つないだ時に決まるので、項目の ON・OFF とは別に、実物を見る。
unsigned Capacity() {
    const Address manager = At(SessionManager);
    if (!manager) return 0;
    const auto list = Call<Address>(SessionList, manager);
    return Call<unsigned>(At(At(list), ListCapacity), list);
}
// Pretendo には、相手の番号で部屋を探す窓口が無い。開いている部屋の一覧をもらい、その中から選ぶ。
__attribute__((noinline)) int OnJoinByOwner(Address self, const std::uint32_t *owner) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (Capacity() != MostSessions) return context.OriginalFunction<int>(self, owner);
    const std::uint32_t wanted = *owner;
    At(self, WantedOwner) = wanted;
    alignas(8) std::uint8_t criteria[CriteriaBytes];
    const auto rules = reinterpret_cast<Address>(criteria);
    Call<Address>(MakeCriteria, rules);
    criteria[CriteriaKind] = KindByAttributes;
    At(rules, CriteriaCount) = MostSessions; // 一覧に入る数と同じでないと、ゲームが断る
    Call<int>(SetLeast, rules, 1);
    Call<int>(SetMost, rules, int(MostPlayers));
    Address found[MostSessions]{};
    const auto count = Call<unsigned>(Search, self, rules, &found[0], MostSessions);
    Session sessions[MostSessions]{};
    const unsigned usable = count < MostSessions ? count : MostSessions;
    for (unsigned i = 0; i < usable; ++i) sessions[i] = {At(found[i], SessionId), At(found[i], SessionOwner)};
    const int index = FindByOwner({sessions, usable}, wanted);
    core::trace::Mark("相手の部屋を探す", count, std::uint32_t(index));
    return index < 0 ? NoSession : Call<int>(JoinById, self, sessions[index].id);
}
const HookSpec guard_hooks[] = {{{ReceivePost, 32, 0xB504C1ED}, reinterpret_cast<Address>(OnReceivePost), HookKind::Mitm}};
const HookSpec join_hooks[] = {{{JoinByOwner, 32, 0x1AE0236A}, reinterpret_cast<Address>(OnJoinByOwner), HookKind::Mitm}};
const CodeCheck checks[] = {{JoinById, 32, 0xFE68F101}, {Search, 32, 0x3BF2316A}, {MakeCriteria, 32, 0x7BF01A36},
                            {SetMost, 32, 0x3EDA8C73}, {SetLeast, 32, 0x3E19B0DD}, {SessionList, 32, 0xD1D5AE56}};
HookBatch guard(NativeHookBackend(), guard_hooks);
HookBatch join(NativeHookBackend(), join_hooks);
bool ready = false;
} // namespace

void Wire() {
    // 守りは、項目が OFF でもいつも効かせる。守りの無いままで、守りのある物のサーバーへはつながない。
    if (guard.Wire() != Result::Ok || !VerifyNative(checks) || patch.Wire() != Result::Ok) return;
    ready = join.Wire() == Result::Ok;
}
void Shutdown() {
    ready = false;
    patch.Shutdown();
    join.Shutdown();
    guard.Shutdown();
}
Result Set(bool on) { return ready ? patch.Set(on) : Result::Unsupported; }
bool IsOn() { return ready && patch.IsApplied(); }
bool TakeBlocked() { return blocked.Take(); }
} // namespace gohan::game::pretendo
