// 掲示板の大きさの守りと、部屋の一覧から相手の部屋を選ぶ決まり。
#include "game/pretendo_rules.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace gohan::game::pretendo;

int main() {
    assert(SafePostBytes(0) == 0 && SafePostBytes(PostBytes) == PostBytes);
    assert(SafePostBytes(PostBytes + 1) == PostBytes && SafePostBytes(0xFFFFFFFF) == PostBytes);

    // 村のデータ。ゲームが送る 9 片（1 片の中身は頭を除いて 0xCFFC まで）は全部通る。
    constexpr std::uint32_t Prefix = 0x10EA, Whole = Prefix + TownBytes, Most = 0xCFFC;
    unsigned chunks = 0;
    for (std::uint32_t at = 0; at < Whole; ++chunks) {
        const std::uint32_t body = Whole - at < Most ? Whole - at : Most;
        assert(SafeTownChunk({1, 0, at, body + 4, Prefix}) && SafeTownChunk({3, 0, at, body + 4, Prefix}));
        at += body;
    }
    assert(chunks == 9);
    const auto safe = [](std::uint32_t offset, std::uint32_t size) { return SafeTownChunk({1, 0, offset, size, Prefix}); };
    assert(safe(Whole - 1, 5) && !safe(Whole - 1, 6));              // 村の終わりを 1 バイトでも超えたら捨てる
    assert(!safe(Whole, 5) && !safe(Whole + 0x1000000, 16));        // 村の外
    assert(!safe(0xFFFFFFFF, 5) && !safe(Prefix, 0xFFFFFFFF));      // 足し算の桁あふれで通さない
    assert(safe(0, Prefix + 4) && !safe(0, Prefix + 3) && !safe(0, 60)); // 付け足しより短い初めの片は、残りの長さが負になる
    assert(!safe(1, Most + 4) && !safe(Prefix - 1, Most + 4));      // 付け足しの途中から始まる片は無い
    assert(!safe(0, 0) && !safe(Prefix, 3) && !safe(Prefix, 4));    // 頭だけ・空
    assert(safe(0, Whole + 4) && !safe(0, Whole + 5));
    assert(!SafeTownChunk({0, 1, Prefix, 100, Prefix}) && !SafeTownChunk({0, 0, Prefix, 100, Prefix})); // 自分がホスト: 自分の村を書き換えさせない
    assert(!SafeTownChunk({1, 2, Prefix, 100, Prefix}));            // ホストでない人から

    // 途中の片を捨てたら、最後の片でも受け取り終えない。位置 0 から送り直されたら、また通す。
    TownStream stream;
    const TownChunk first{1, 0, 0, Most + 4, Prefix}, second{1, 0, Most, Most + 4, Prefix}, last{1, 0, Whole - 100, 104, Prefix};
    assert(stream.Accept(first) && stream.Accept(second) && stream.Accept(last));
    assert(stream.Accept(first) && !stream.Accept({1, 0, Whole, 104, Prefix}) && !stream.Accept(second) && !stream.Accept(last));
    assert(stream.Accept(first) && stream.Accept(second));
    // ほかの客が壊れた片を送っても、ホストからの受け取りは続く。
    assert(!stream.Accept({1, 2, Whole, 104, Prefix}) && !stream.Accept({1, 2, 0, Most + 4, Prefix}) && stream.Accept(last));
    assert(!stream.Accept({1, 0, 0, 4, Prefix}) && !stream.Accept(last)); // 短い初めの片

    // オンラインの島では、先頭の人からの正しい形の片でも、全部断る。
    assert(OnIsland(2) && !OnIsland(0) && !OnIsland(1));
    assert(!SafeTownChunk({1, 0, 0, Most + 4, Prefix, true}) && !SafeTownChunk({1, 0, Whole - 100, 104, Prefix, true}));
    TownStream visit;
    assert(visit.Accept(first) && !visit.Accept({1, 0, Most, Most + 4, Prefix, true}) && visit.Accept(second));

    // マイデザイン。送る側と同じ組み立て方で知らせを作る。
    constexpr std::uint32_t Swap = 0x8000, Reset = 0x4000, Nothing = 0xFFFF;
    const auto player = [](std::uint32_t save, std::uint32_t index) { return save << 4 | index; };
    const auto judge = [](std::uint32_t first, std::uint32_t high, std::uint32_t sender, bool island = false, bool players = true, bool display = true) {
        return JudgeDesign(ReadDesignEdit(high << 16 | first), sender, island, players, display);
    };
    using enum DesignAnswer;
    constexpr std::uint32_t Mine = 4, Theirs = 5, Shop = 0x203;
    // 持ち主が自分の物を変える: 写す・入れ替える・初めの絵に戻す。
    assert(judge(player(Theirs, 0), player(Theirs, 9), Theirs) == Take && judge(player(Theirs, 1), player(Theirs, 2) | Swap, Theirs) == Take);
    assert(judge(Nothing, player(Theirs, 3) | Reset, Theirs) == Take && judge(Nothing, player(Theirs, 3) | Reset, Theirs, true) == Take);
    // ほかの人の物は、どのやり方でも変えられない。入れ替えは、どちらの側にあっても。
    assert(judge(player(Mine, 0), player(Theirs, 0), Theirs) == NotTheirs && judge(Nothing, player(Mine, 0) | Reset, Theirs) == NotTheirs);
    assert(judge(player(Mine, 0), player(Theirs, 0) | Swap, Theirs) == NotTheirs && judge(player(Theirs, 0), player(Mine, 0) | Swap, Theirs) == NotTheirs);
    assert(judge(player(Mine, 0), Shop, Theirs) == NotTheirs && judge(player(Mine, 0), Shop | Swap, Theirs) == NotTheirs);
    assert(judge(player(Mine, 0), player(Theirs, 0), 0xFF) == NotTheirs && judge(player(8, 0), player(8, 1), 8) == NotTheirs);
    // たずねた村の店: 飾る・入れ替える・もらう。
    assert(judge(Shop, player(Theirs, 2), Theirs) == Take && judge(player(Theirs, 2), Shop | Swap, Theirs) == Take &&
           judge(player(Theirs, 2), Shop, Theirs) == Take);
    // 島では、村の側を変えられない。もらうだけなら村は変わらない。項目を切れば元のまま。
    for (const std::uint32_t town : {0x120u, 0x203u, 0x307u, 0x430u, 0x500u, 0x607u}) {
        assert(judge(town, player(Theirs, 2), Theirs) == Take && judge(town, player(Theirs, 2), Theirs, true) == IslandDisplay);
        assert(judge(player(Theirs, 2), town | Swap, Theirs, true) == IslandDisplay && judge(Nothing, town | Reset, Theirs, true) == IslandDisplay);
        assert(judge(player(Theirs, 2), town, Theirs, true) == Take && judge(town, player(Theirs, 2), Theirs, true, true, false) == Take);
    }
    // 無い番号は、読むだけでも断る。
    for (const std::uint32_t bad : {0x00Au, 0x080u, 0x1A0u, 0x208u, 0x308u, 0x440u, 0x608u, 0x700u, 0xF00u}) {
        assert(!ValidDesign(bad) && judge(bad, player(Theirs, 0), Theirs) == NotTheirs && judge(player(Theirs, 0), bad, Theirs) == NotTheirs);
        assert(judge(Nothing, bad | Reset, Theirs) == NotTheirs);
    }
    assert(judge(Nothing, player(Theirs, 0), Theirs) == NotTheirs && !ValidDesign(0x1000));
    // 2 つの項目は別々に切れる。
    assert(judge(player(Mine, 0), player(Theirs, 0), Theirs, true, false, true) == Take);
    assert(judge(Shop, player(Theirs, 0), Theirs, true, false, true) == IslandDisplay);

    // セーブを丸ごと受け取る転送。
    const auto host = [](std::uint32_t me, std::uint32_t sender, std::uint32_t size, std::uint8_t id) {
        return SafeProfile({HostProfile, me, sender, size, id, true});
    };
    assert(host(1, 0, HostProfileBytes, 7) && host(3, 0, HostProfileBytes, 7));
    assert(!host(1, 0, HostProfileBytes, 4) && !host(1, 2, HostProfileBytes, 7) && !host(0, 1, HostProfileBytes, 7) && !host(1, 0, HostProfileBytes - 1, 7));
    for (const std::uint32_t kind : {JoinProfile, SavedProfile}) {
        for (std::uint32_t sender = 1; sender < 4; ++sender)
            assert(SafeProfile({kind, 0, sender, 42163, 0, false}) && SafeProfile({kind, 0, sender, 42163, 0, true}));
        assert(!SafeProfile({kind, 1, 0, 42163, 0, true}) && SafeProfile({kind, 1, 0, 42163, 0, false}));
    }

    const Session sessions[] = {{100, 7}, {101, 0}, {102, 9}, {103, 9}};
    assert(FindByOwner(sessions, 7) == 0);
    assert(FindByOwner(sessions, 9) == 2); // 同じ相手の部屋が 2 つなら、先の物
    assert(FindByOwner(sessions, 8) == -1);
    assert(FindByOwner(sessions, 0) == -1); // 持ち主の無い部屋に入らない
    assert(FindByOwner({}, 7) == -1);

    constexpr std::uint32_t Ours = PrivateNotice * NoticeUnit;
    assert(Sort(Ours, 5, PrivateMark, 5) == Letter::ForMe);
    assert(Sort(Ours, 5, PrivateMark, 6) == Letter::ForOther);
    assert(Sort(Ours, 0, PrivateMark, 0) == Letter::ForOther); // 自分の番号が分からない時は、出さない
    assert(Sort(Ours, 5, 0, 5) == Letter::NotOurs);            // ほかの物が同じ種類を使っても、触らない
    for (const std::uint32_t type : {101u, 102u, 103u, 109u}) assert(Sort(type * NoticeUnit, 5, PrivateMark, 5) == Letter::NotOurs);
    std::puts("pretendo: ok");
}
