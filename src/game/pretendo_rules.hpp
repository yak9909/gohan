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

// マイデザインの番号。ビット 8〜11 が置き場の種類、4〜7 が持ち主、0〜3 が何枚目か。
// 種類 0 はプレイヤーが持つ 10 枚。1〜6 は村の側（住民の服・エイブルシスターズの展示・リサイクルの店・家・旗・地面）。
constexpr bool PlayersDesign(std::uint32_t id) { return id >> 8 == 0; }
constexpr std::uint32_t DesignOwner(std::uint32_t id) { return id >> 4 & 15; } // プレイヤーのセーブの番号（0〜7）
constexpr bool ValidDesign(std::uint32_t id) {
    const std::uint32_t owner = DesignOwner(id), index = id & 15;
    switch (id >> 8) {
    case 0: return owner < 8 && index < 10;
    case 1: return owner < 10;
    case 2: case 3: case 6: return index < 8;
    case 4: return owner < 4;
    case 5: return true;
    default: return false; // 置き場が無い。ゲームは 0 番地の近くへ書いてしまう
    }
}
// デザインを変えた人から届く知らせ。second を first へ写す・入れ替える・second を初めの絵に戻す、のどれか。
struct DesignEdit {
    std::uint32_t first, second;
    bool swap, reset;
};
constexpr DesignEdit ReadDesignEdit(std::uint32_t word) {
    const std::uint32_t high = word >> 16;
    const bool swap = high & 0x8000;
    return {word & 0xFFFF, high & 0x0FFF, swap, !swap && (high & 0x4000)};
}
enum class DesignAnswer { Take, NotTheirs, IslandDisplay };
// sender: 送った人のセーブの番号。プレイヤーの 10 枚は、持ち主が送った時だけ変えてよい。
// 村の側は、たずねた人も店に飾れるので持ち主を見ない。オンラインの島では、変える場面が無いので断れる。
constexpr DesignAnswer JudgeDesign(const DesignEdit &e, std::uint32_t sender, bool island, bool guard_players, bool guard_display) {
    const bool writes_first = !e.reset, writes_second = e.swap || e.reset;
    const auto theirs = [sender](std::uint32_t id) { return !PlayersDesign(id) || DesignOwner(id) == sender; };
    if (guard_players && ((!e.reset && !ValidDesign(e.first)) || !ValidDesign(e.second) || (writes_first && !theirs(e.first)) ||
                          (writes_second && !theirs(e.second)))) return DesignAnswer::NotTheirs;
    if (guard_display && island && ((writes_first && !PlayersDesign(e.first)) || (writes_second && !PlayersDesign(e.second))))
        return DesignAnswer::IslandDisplay;
    return DesignAnswer::Take;
}

// プレイヤーのセーブを丸ごと受け取る転送。中にマイデザインも入っている。
enum Transfer : std::uint32_t { JoinProfile = 6, SavedProfile = 11, TownData = 12, HostProfile = 14 };
inline constexpr std::uint32_t HostProfileBytes = 50599; // 島の先頭の人が送る物の長さ
inline constexpr std::uint8_t HostSaveId = 7;            // 島の先頭の人のセーブを置く番号
struct ProfileChunk {
    std::uint32_t kind, me, sender, size;
    std::uint8_t save_id; // 頭の 1 バイト。島の先頭の人からの物だけが、置く番号に使う
    bool island;
};
constexpr bool SafeProfile(const ProfileChunk &c) {
    // 置く番号は送り手が決める。自分の番号を入れられると、自分のセーブが置き換わる。
    if (c.kind == HostProfile) return c.me != 0 && c.sender == 0 && c.size >= HostProfileBytes && c.save_id == HostSaveId;
    // 置く番号は「送り手 + 3」。先頭の人だと 3、つまり村の 4 人目の住人になる。島では、それが自分の村の住人。
    if (c.kind == JoinProfile || c.kind == SavedProfile) return !(c.island && c.sender == 0);
    return true;
}

// 直しと守り。どれも、初めから効かせる。
enum Fix : unsigned {
    IslandRoom = 1u << 0, FriendRoom = 1u << 1, PrivateChat = 1u << 2, PostGuard = 1u << 3, TownGuard = 1u << 4,
    DesignGuard = 1u << 5, IslandDisplay = 1u << 6, AllFixes = 127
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
