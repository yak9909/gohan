// 掲示板の大きさの守りと、部屋の一覧から相手の部屋を選ぶ決まり。
#include "game/pretendo_rules.hpp"
#include <cassert>
#include <cstdio>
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
    std::puts("pretendo: ok");
}
