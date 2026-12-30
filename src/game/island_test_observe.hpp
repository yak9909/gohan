#pragma once
#include <array>
#include <cstdint>

namespace gohan::game::island_test_observe {
enum class Event : std::uint8_t {
    None, Start, Reserved, CancelRequested, ExitRequested, ExitComplete, Error, Match, NotFound,
    Entered, Received, PeerMaskReduced, IdentityUnavailable, PeerMaskAdded, ReadinessLost,
    JoinAccepted
};
// DEVのみ、8B/件の匿名記録。時刻は最初の観測/Clearからの単調時計ms。
// roster: 下位4bit=登録枠、上位4bit=成立枠。readyOwn: 下位4bit=受信済、上位4bit=自己枠。
// flags: bit0=成立済み島、bit1=全枠読取成立。ID、名前、セッション番号は保持しない。
struct Record {
    std::uint32_t elapsed = 0;
    Event event = Event::None;
    std::uint8_t roster = 0, readyOwn = 0, flags = 0;
};
static_assert(sizeof(Record) == 8);
inline constexpr unsigned Capacity = 24;
struct Trace {
    std::array<Record, Capacity> entries{};
    std::uint32_t base = 0;
    std::uint8_t next = 0, count = 0, roster = 0, readyOwn = 0, flags = 0;
    bool started = false;
};
#ifdef GOHAN_DEV
extern Trace island_test_trace;
bool CopyTrace(Trace &out);
// 同じゲームのフレームスレッドでのみ呼ぶ。停止ダンプでentries/count/nextを読む。
// ExitCompleteは単なる表示消失ではなく純正退出・排出確認後、呼出側だけが記録する。
void Clear();
void Mark(Event event);
// 検証走査中は対象指定のない観測を止め、同じフレームでの二重観測を避ける。
// 走査の開始・末尾の呼出側だけが設定する。通信動作は変えない。
void SetScanning(bool scanning);
void Step(std::uint32_t expected = 0);
#else
inline void Clear() {}
inline void Mark(Event) {}
inline void SetScanning(bool) {}
inline void Step(std::uint32_t = 0) {}
#endif
}
