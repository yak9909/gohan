#pragma once
#include <cstdint>

namespace gohan::game::fgobj {
// 村の物体の描画の一覧（{+4 先頭, +8 末尾}、ノードは {+4 前, +8 次, +12 物体}）から、
// マイデザイン（物体 +100 のアイテム番号の下位 15 ビットが 0x9D）のノードだけを own（3 語）へ移す。
// 移した数を返す。壊れた一覧は辿るのをやめ、それまでに移した分だけを own に残す。
// 移したノードは、呼ぶ側が必ずゲームの描画関数で描いて一覧から外すこと（つながりが 0 に戻らないと、次のフレームで一覧に入らない）。
template<class Read, class Read16, class Write, class Plausible>
unsigned MoveMyDesigns(std::uintptr_t list, std::uint32_t *own, Read read, Read16 read16, Write write, Plausible plausible) {
    constexpr std::uintptr_t head = 4, tail = 8, prev_of = 4, next_of = 8, object_of = 12, item_of = 100;
    constexpr std::uint16_t my_design = 0x9D;
    constexpr unsigned max_walk = 4096;
    own[0] = own[1] = own[2] = 0;
    unsigned moved = 0;
    std::uintptr_t n = read(list + head);
    for (unsigned k = 0; n && k < max_walk; ++k) {
        if (!plausible(n)) break;
        const std::uintptr_t next = read(n + next_of), object = read(n + object_of);
        if (plausible(object) && (read16(object + item_of) & 0x7FFFu) == my_design) {
            const std::uintptr_t prev = read(n + prev_of);
            // 前後のどちらかが壊れていたら、外さずに辿るのをやめる（妥当でない番地へ書かない）。
            if ((prev && !plausible(prev)) || (next && !plausible(next))) break;
            if (prev) write(prev + next_of, next); else write(list + head, next);
            if (next) write(next + prev_of, prev); else write(list + tail, prev);
            write(n + next_of, 0);
            if (own[1]) { write(own[2] + next_of, n); write(n + prev_of, own[2]); }
            else { own[1] = static_cast<std::uint32_t>(n); write(n + prev_of, 0); }
            own[2] = static_cast<std::uint32_t>(n);
            ++moved;
        }
        n = next;
    }
    return moved;
}
} // namespace gohan::game::fgobj
