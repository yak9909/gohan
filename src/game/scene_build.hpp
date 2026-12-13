#pragma once
#include <cstddef>
#include <cstdint>

namespace gohan::game::scene {
// GridCursor と同じく評価器のキャッシュを追加確保しない。
// 必ずその場に展開する。展開されずに番地の定数が引数で届くと、GCC は「関数でない物への呼び出し」と見て
// 呼び出しを到達しない扱いにし、以後の組み立てを丸ごと消す（-Os。カーソルが一度も組み上がらなかった）。
template<class Build>
[[gnu::always_inline]] inline bool BuildCursorAnimation(Build build, void *animation, void *holder, void *resource, void *allocator) {
    return build(animation, holder, resource, allocator, char{0}) != 0;
}
// InstancedDraw::DisableDepthWrite と同じ欄・上限。ゲームの型と番地はこの層だけで扱う。
template<class Read, class Readable, class IsMaterial, class Write>
void DisableCursorDepthWrite(std::uintptr_t node, Read read, Readable readable, IsMaterial is_material, Write write) {
    constexpr std::size_t materials = 0x164, fragment = 0x50, flags = 280, key = 720, max_materials = 16;
    if (!node || !readable(node + materials, 4)) return;
    const auto array = read(node + materials);
    if (!array || !readable(array, 4 * max_materials)) return;
    for (unsigned i = 0; i < max_materials; ++i) {
        const auto material = read(array + 4 * i);
        if (!is_material(material) || !readable(material + fragment, 4)) break;
        const auto frag = read(material + fragment);
        if (!frag || !readable(frag, key + 4)) continue;
        write(frag + flags, read(frag + flags) & ~2u);
        write(frag + key, 0);
    }
}
}
