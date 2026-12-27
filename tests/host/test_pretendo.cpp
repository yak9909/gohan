// 掲示板の大きさの守りと、部屋の一覧から相手の部屋を選ぶ決まり。
#include "game/pretendo_rules.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace gohan::game::pretendo;

int main() {
    assert(SafePostBytes(0) == 0 && SafePostBytes(PostBytes) == PostBytes);
    assert(SafePostBytes(PostBytes + 1) == PostBytes && SafePostBytes(0xFFFFFFFF) == PostBytes);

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
