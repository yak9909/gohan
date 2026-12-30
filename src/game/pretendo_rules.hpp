#pragma once
#include <cstdint>
#include <span>

namespace gohan::game::pretendo {
// 掲示板の書き込み 1 件の大きさ。受け取る側の置き場も、ちょうどこの大きさ。
inline constexpr std::uint32_t PostBytes = 0x1AC;
constexpr std::uint32_t SafePostBytes(std::uint32_t received) { return received > PostBytes ? PostBytes : received; }

// 村をたずねた時に、ホストから分けて届く村のデータの 1 片。
// 片の頭 4 バイトが、全体（初めの付け足し＋村）の中の位置。付け足しは、位置 0 の片にだけ、まるごと入る。
inline constexpr std::uint32_t TownBytes = 0x71880, TownOffsetBytes = 4;
struct TownChunk {
    std::uint32_t me, sender;     // 通信の番号。0 がホスト
    std::uint32_t offset, size;   // 片の頭の位置と、頭を含む片の長さ
    std::uint32_t prefix;         // 付け足しの長さ
    bool island = false;          // オンラインの島にいる。島では村を送り合わない
};
// 島かどうかは、つなぎ方の種類だけで決める。ゲームの島の印は、ほかの人からの通信で立てたり消したりできるので使わない。
inline constexpr std::uint8_t IslandMode = 2;
constexpr bool OnIsland(std::uint8_t mode) { return mode == IslandMode; }
// 村のデータを受け取ってよい場面か。村を送るのは、たずねた村のホストだけ。
constexpr bool ExpectsTown(const TownChunk &c) { return !c.island && c.me != 0 && c.sender == 0; }
// ゲームは位置も長さも送り手も確かめずに、村のデータの上へ写す。正しい片だけを通す。
constexpr bool SafeTownChunk(const TownChunk &c) {
    if (!ExpectsTown(c)) return false;
    if (c.size <= TownOffsetBytes) return false;
    const std::uint32_t body = c.size - TownOffsetBytes;
    if (c.offset < c.prefix) return c.offset == 0 && body >= c.prefix && body - c.prefix <= TownBytes;
    const std::uint32_t at = c.offset - c.prefix;
    return at < TownBytes && body <= TownBytes - at;
}
// ゲームは、最後の片が届けば、途中が抜けていても受け取り終えた事にする。
// 1 片を捨てたら、ホストが初めから送り直すまで、残りも通さない。ホストでない人の片では、正しい受け取りを止めない。
struct TownStream {
    bool broken = false;
    constexpr bool Accept(const TownChunk &c) {
        if (!ExpectsTown(c)) return false;
        if (c.offset == 0) broken = false;
        if (!SafeTownChunk(c)) broken = true;
        return !broken;
    }
};

// 直しと守り。どれも、初めから効かせる。
enum Fix : unsigned {
    IslandRoom = 1u << 0, FriendRoom = 1u << 1, PrivateChat = 1u << 2, PostGuard = 1u << 3, TownGuard = 1u << 4, AllFixes = 31
};

// 個人あてのチャットを乗せる、フレンドへのお知らせ。104〜108 は、ゲームが使わず、受け取っても捨てる。
inline constexpr std::uint32_t PrivateNotice = 108, NoticeUnit = 1000; // 届く時は、種類が 1000 倍になる
inline constexpr std::uint32_t PrivateMark = 0x314E4847;               // gohan が送った印
enum class Letter { NotOurs, ForOther, ForMe };
// 自分の番号が分からない時（0）は、出さない。人あての文を、間違って見せないため。
constexpr Letter Sort(std::uint32_t type, std::uint32_t to, std::uint32_t mark, std::uint32_t me) {
    if (type / NoticeUnit != PrivateNotice || mark != PrivateMark) return Letter::NotOurs;
    return me && to == me ? Letter::ForMe : Letter::ForOther;
}

struct Session { std::uint32_t id, owner; };
// 一覧の中から、相手の部屋を探す。無ければ -1。
constexpr int FindByOwner(std::span<const Session> sessions, std::uint32_t owner) {
    if (!owner) return -1; // 0 は「持ち主が無い」の印
    for (std::size_t i = 0; i < sessions.size(); ++i) if (sessions[i].owner == owner) return int(i);
    return -1;
}
} // namespace gohan::game::pretendo
