// 止まった時に残すメモリの写し: 残す領域の選び方と、ファイルの中の位置。
#include "game/memory_image.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace gohan::core;
using namespace gohan::game;

namespace {
std::vector<crash::Region> map;
bool Find(std::uint32_t at, crash::Region &out) {
    for (const auto &r : map) if (at >= r.base && std::uint64_t(at) < std::uint64_t(r.base) + r.size) { out = r; return true; }
    return false;
}
std::uint32_t Word(std::uint32_t) { return 0; }
constexpr crash::Memory memory{Find, Word};
} // namespace

int main() {
    // 間を埋めて、本物と同じく、どの番地にも領域がある形にする。
    const auto add = [](std::uint32_t base, std::uint32_t end, std::uint32_t permissions) { map.push_back({base, end - base, permissions, 0}); };
    add(0x00000000, 0x00100000, 0);
    add(0x00100000, 0x008F0000, 5);
    add(0x008F0000, 0x00AF0000, 3);
    add(0x00AF0000, 0x07000000, 0);
    add(0x07000000, 0x07200000, 7);
    add(0x07200000, 0x0FFFC000, 0);
    add(0x0FFFC000, 0x10000000, 3);
    add(0x10000000, 0x10001000, 3); // 共有メモリ。入れない
    add(0x10001000, 0x1EC00000, 0);
    add(0x1EC00000, 0x1F600000, 3); // 入出力。絶対に入れない
    add(0x1F600000, 0x30000000, 0);
    add(0x30000000, 0x34000000, 3);
    add(0x34000000, 0xFFFFF000, 0);
    static memory_image::Part parts[memory_image::MaxParts];
    std::uint32_t total = 0;
    const unsigned count = memory_image::Collect(memory, parts, total);
    assert(count == 4);
    const std::uint32_t begins[] = {0x008F0000, 0x07000000, 0x0FFFC000, 0x30000000}, sizes[] = {0x200000, 0x200000, 0x4000, 0x4000000};
    std::uint32_t offset = 64 + 4 * 16;
    for (unsigned i = 0; i < count; ++i) {
        assert(parts[i].address == begins[i] && parts[i].size == sizes[i] && parts[i].offset == offset);
        offset += sizes[i];
    }
    assert(total == offset);
    for (const auto &range : memory_image::Ranges) assert(range.end <= 0x1EC00000 || range.begin >= 0x20000000);
    map.clear();
    assert(!memory_image::Collect(memory, parts, total) && !total);
    std::puts("memory image: ok");
}
