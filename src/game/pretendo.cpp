#include "game/pretendo.hpp"
#include "core/signal.hpp"
#include "core/trace.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/pretendo_rules.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gohan::game::pretendo {
namespace {
using Address = std::uintptr_t;
template <class T = std::uint32_t> T &At(Address base, Address offset = 0) { return *reinterpret_cast<T *>(base + offset); }

// 掲示板の書き込みを受け取る。置き場より長い物も、そのまま写してしまう。
constexpr Address ReceivePost = 0x001844B4;
// 村をたずねた時に、村のデータの 1 片を受け取る。片の位置と長さのまま、自分の村のデータの上へ写してしまう。
constexpr Address ReceiveTown = 0x00187030, TownPrefix = 0x0094D64C; // 付け足しの長さ
constexpr unsigned MyIndex = 0x13268; // 通信の係の中。この処理が、自分の番号として読む所
constexpr unsigned ConnectMode = 0x13266; // 同じ係の中。つなぎ方の種類
// 相手（フレンド）の番号から部屋を探して入る。
constexpr Address JoinByOwner = 0x005129F4;
constexpr Address JoinById = 0x00513510, Search = 0x00510114, MakeCriteria = 0x0040A8F0, SetMost = 0x0040A038, SetLeast = 0x0040A058;
constexpr Address SessionList = 0x0044AD88, SessionManager = 0x0096EA7C;
// 個人あての文を送る・フレンドへのお知らせを送る・お知らせを受け取る。
constexpr Address SendPrivate = 0x00511EA0, SendNotice = 0x00513890, ReceiveNotice = 0x0051355C;
constexpr Address MakeText = 0x003CFF8C, FreeText = 0x003D003C, TextLength = 0x0072CAFC;
constexpr Address FriendService = 0x009778B4; // ゲームが開いたままにしている、フレンドのサービスの窓口
constexpr unsigned NoticeFrom = 8, NoticeType = 12, NoticeTo = 16, NoticeMark = 20, NoticeText = 24, TextChars = 4; // お知らせの中
constexpr unsigned ChatArrived = 88;            // 部屋の係の中。チャットが届いた時に呼ぶ関数
constexpr unsigned WantedOwner = 32;            // 部屋の係の中
constexpr unsigned CriteriaBytes = 2592, CriteriaKind = 4, CriteriaCount = 12;
constexpr unsigned SessionId = 8, SessionOwner = 0x444;
constexpr unsigned ListCapacity = 28;           // 一覧の関数表の中
constexpr unsigned KindByAttributes = 2, MostPlayers = 4;
constexpr int NoSession = int(0x80000006);      // ゲームが、部屋が無い時に返す値
constexpr unsigned MostSessions = 18;

template <class R, class... Args> R Call(Address function, Args... args) { return reinterpret_cast<R (*)(Args...)>(function)(args...); }

constexpr std::uint32_t MovR1 = 0xE3A01000, MovR2 = 0xE3A02000;
const PatchWord server_words[] = {
    // ゲームのサーバーの番号 0x86201。Pretendo は、掲示板の守りがある物だけを 0x86202 で受け付ける。
    {0x0050E278, 0x00086202, 0x1A722D3F}, {0x00513508, 0x00086202, 0x1A722D3F}, {0x00514094, 0x00086202, 0x1A722D3F},
};
const PatchWord island_words[] = {
    // 自分で島の部屋を作る時の種類（3002）と、「募集中」の印を付け直す時の属性の番号・値。Pretendo の側に合わせる。
    {0x00513420, 33, 0x5FDE9E03}, {0x00513C38, MovR1 | 1, 0x006FBBCC}, {0x00513C3C, MovR2 | 0, 0x36B1F1B2},
};
const PatchWord friend_words[] = {
    // 部屋の一覧に入る数。元は 1。
    {0x0051181C, MovR1 | MostSessions, 0x12DA1422},
};
PatchSet server(NativePatchMemory(), server_words), island(NativePatchMemory(), island_words), friends(NativePatchMemory(), friend_words);
core::Signal private_chat; // 個人あてのチャットを、お知らせに乗せ替えている
unsigned kept = AllFixes;

core::Signal blocked, unguarded, blocked_town, unguarded_town; // unguarded: 守りを切っている
__attribute__((noinline)) void OnReceivePost(unsigned from, const void *post, std::uint32_t size) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const auto safe = unguarded.Get() ? size : SafePostBytes(size);
    if (safe != size) {
        blocked.Set();
        core::trace::Mark("長すぎる掲示板", from, size);
    }
    context.OriginalFunction<void>(from, post, safe);
}

TownStream town_stream; // 受け取りの処理だけが触る
__attribute__((noinline)) void OnReceiveTown(unsigned from, const void *chunk, std::uint32_t size) {
    if (!unguarded_town.Get()) {
        const Address net = At(generated::g_NetGameMgrPtr_addr);
        if (!net || !chunk) return;
        std::uint32_t offset = 0;
        if (size >= TownOffsetBytes) std::memcpy(&offset, chunk, sizeof(offset));
        const TownChunk piece{At<std::uint8_t>(net, MyIndex), from, offset, size, At(TownPrefix),
                              OnIsland(At<std::uint8_t>(net, ConnectMode))};
        const bool known = town_stream.broken;
        if (!town_stream.Accept(piece)) {
            // 切り詰めずに捨てる。続けて捨てる残りの片では、もう知らせない。
            if (known && ExpectsTown(piece)) return;
            blocked_town.Set();
            core::trace::Mark("壊れた村のデータ", from << 24 | (size & 0xFFFFFF), offset);
            return;
        }
    }
    CTRPluginFramework::HookContext::GetCurrent().OriginalFunction<void>(from, chunk, size);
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
// フレンドの間で使う、自分の番号。取れない時は 0。
std::uint32_t MyNumber() {
    const Handle service = At<Handle>(FriendService);
    if (!service) return 0;
    std::uint32_t *command = getThreadCommandBuffer();
    command[0] = 0x00050000; // 自分のフレンドキー
    if (svcSendSyncRequest(service) < 0 || std::int32_t(command[1]) < 0) return 0;
    return command[2];
}
// Pretendo は、個人あての文を受け取っても配らない。フレンドへのお知らせに、相手の番号を付けて送る。
__attribute__((noinline)) int OnSendPrivate(Address self, const std::uint32_t *to, const char16_t *text) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    if (!private_chat.Get() || !text) return context.OriginalFunction<int>(self, to, text);
    std::uint32_t holder[2]{};
    const auto made = Call<Address>(MakeText, &holder[0], text);
    const int sent = Call<int>(SendNotice, self, PrivateNotice, *to, PrivateMark, made);
    Call<void>(FreeText, &holder[0]);
    core::trace::Mark("個人チャットを送る", *to, std::uint32_t(sent));
    return sent;
}
__attribute__((noinline)) int OnReceiveNotice(Address self, Address notice, int fresh) {
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const std::uint32_t type = At(notice, NoticeType), to = At(notice, NoticeTo), mark = At(notice, NoticeMark);
    if (Sort(type, to, mark, 0) == Letter::NotOurs) return context.OriginalFunction<int>(self, notice, fresh);
    if (!private_chat.Get() || Sort(type, to, mark, MyNumber()) != Letter::ForMe) return 0;
    const auto arrived = At(self, ChatArrived);
    if (!arrived) return 0;
    std::uint32_t from = At(notice, NoticeFrom);
    const auto length = Call<unsigned>(TextLength, notice + NoticeText);
    core::trace::Mark("個人チャットが届いた", from, length);
    // 最後の 0 は、個人あての印。
    return Call<int>(arrived, &from, At<const char16_t *>(notice, NoticeText + TextChars), length, 0);
}
const HookSpec guard_hooks[] = {{{ReceivePost, 32, 0xB504C1ED}, reinterpret_cast<Address>(OnReceivePost), HookKind::Mitm},
                                {{ReceiveTown, 32, 0x4268224A}, reinterpret_cast<Address>(OnReceiveTown), HookKind::Mitm}};
const HookSpec join_hooks[] = {{{JoinByOwner, 32, 0x1AE0236A}, reinterpret_cast<Address>(OnJoinByOwner), HookKind::Mitm},
                               {{SendPrivate, 32, 0x1C9568C0}, reinterpret_cast<Address>(OnSendPrivate), HookKind::Mitm},
                               {{ReceiveNotice, 32, 0x52C4413E}, reinterpret_cast<Address>(OnReceiveNotice), HookKind::Mitm}};
const CodeCheck checks[] = {{JoinById, 32, 0xFE68F101}, {Search, 32, 0x3BF2316A}, {MakeCriteria, 32, 0x7BF01A36},
                            {SetMost, 32, 0x3EDA8C73}, {SetLeast, 32, 0x3E19B0DD}, {SessionList, 32, 0xD1D5AE56},
                            {SendNotice, 32, 0xFFFF10F9}, {MakeText, 32, 0x6ED52208}, {FreeText, 32, 0xD95B1C52}, {TextLength, 32, 0x54A8141A}};
HookBatch guard(NativeHookBackend(), guard_hooks);
HookBatch join(NativeHookBackend(), join_hooks);
bool ready = false;
// 直しは、つなぐ項目が ON の間だけ効かせる。
Result Apply(bool on) {
    const auto wants = [on](Fix fix) { return on && (kept & fix) != 0; };
    private_chat.Set(wants(PrivateChat));
    const auto a = island.Set(wants(IslandRoom)), b = friends.Set(wants(FriendRoom));
    return a != Result::Ok ? a : b;
}
} // namespace

void Wire() {
    // 守りのフックが入らない版では、つなぐ項目も使わせない。守りのある物の番号を名乗るため。
    if (guard.Wire() != Result::Ok || !VerifyNative(checks) || server.Wire() != Result::Ok ||
        island.Wire() != Result::Ok || friends.Wire() != Result::Ok) return;
    ready = join.Wire() == Result::Ok;
}
void Shutdown() {
    ready = false;
    private_chat.Set(false);
    for (auto *one : {&server, &island, &friends}) one->Shutdown();
    join.Shutdown();
    guard.Shutdown();
}
Result Set(bool on) {
    if (!ready) return Result::Unsupported;
    if (const auto result = Apply(on); result != Result::Ok) { Apply(false); return result; }
    const auto result = server.Set(on);
    if (on && result != Result::Ok) Apply(false);
    return result;
}
Result Keep(unsigned fixes) {
    kept = fixes & AllFixes;
    unguarded.Set(!(kept & PostGuard));
    unguarded_town.Set(!(kept & TownGuard));
    return ready ? Apply(server.IsApplied()) : Result::Unsupported;
}
bool IsOn() { return ready && server.IsApplied(); }
bool TakeBlocked() { return blocked.Take(); }
bool TakeBlockedTown() { return blocked_town.Take(); }
} // namespace gohan::game::pretendo
