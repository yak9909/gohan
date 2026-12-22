#include "game/cgfx_models.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

namespace {
void Put(std::vector<std::uint8_t> &b, std::size_t at, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) b.at(at + i) = std::uint8_t(value >> (i * 8));
}
std::vector<std::uint8_t> Image() { // モデル 2 つ: body と lid
    std::vector<std::uint8_t> b(0x80);
    std::memcpy(b.data(), "CGFX", 4);
    Put(b, 0x1C, 2); Put(b, 0x20, 0x10);           // 表は 0x30
    std::memcpy(b.data() + 0x30, "DICT", 4);
    Put(b, 0x38, 2);
    Put(b, 0x54, 0x70 - 0x54); Put(b, 0x64, 0x78 - 0x64); // 1 件目と 2 件目の名前
    std::memcpy(b.data() + 0x70, "body", 5);
    std::memcpy(b.data() + 0x78, "lid", 4);
    return b;
}
} // namespace
int main() {
    using gohan::game::cgfx::ModelName;
    char name[8];
    auto b = Image();
    assert(ModelName(b.data(), b.size(), 0, name, sizeof(name)) == 2 && !std::strcmp(name, "body"));
    assert(ModelName(b.data(), b.size(), 1, name, sizeof(name)) == 2 && !std::strcmp(name, "lid"));
    assert(ModelName(b.data(), b.size(), 9, name, sizeof(name)) == 2 && !std::strcmp(name, "body")); // 範囲の外は 0 番
    assert(!ModelName(b.data(), b.size(), 0, name, 4)); // 名前が入り切らない
    assert(!ModelName(b.data(), 0x7A, 1, name, sizeof(name))); // 名前の途中で像が終わる
    assert(!ModelName(b.data(), 0x60, 0, name, sizeof(name)));
    for (const std::size_t at : {std::size_t(0), std::size_t(0x1C), std::size_t(0x20), std::size_t(0x30), std::size_t(0x38), std::size_t(0x54)}) {
        auto bad = b;
        Put(bad, at, 0x7FFFFFFF);
        assert(!ModelName(bad.data(), bad.size(), 0, name, sizeof(name)));
    }
    std::puts("cgfx_models: ok");
}
