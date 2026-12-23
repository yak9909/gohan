// 差し替えるモデルの検査（game/item_model_check）。ゲームのデータは使わず、その場で小さなモデルを組み立てる。
#include "game/item_model_check.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace gohan::game::item_model;
namespace {
struct Builder {
    std::vector<std::uint8_t> bytes;
    std::size_t Add(std::size_t size) { const auto at = (bytes.size() + 3) & ~std::size_t(3); bytes.resize(at + size); return at; }
    void Put(std::size_t at, std::uint32_t v) { std::memcpy(&bytes[at], &v, 4); }
    void Link(std::size_t at, std::size_t to) { Put(at, std::uint32_t(to - at)); }
    std::size_t Text(const char *s) { const auto n = std::strlen(s) + 1, at = Add(n); std::memcpy(&bytes[at], s, n); return at; }
    // 1 つだけ入った辞書。field は個数の欄。
    void Dict(std::size_t field, const char *name, std::size_t value) {
        const auto d = Add(0x1C + 16);
        std::memcpy(&bytes[d], "DICT", 4);
        Put(d + 8, 1);
        Put(d + 0x0C, 0xFFFFFFFF); // 根。左の子が 1 番
        Put(d + 0x10, 1);
        unsigned bit = 0;
        while (!(name[0] >> bit & 1)) ++bit;
        Put(d + 0x1C, bit);          // 比べるビット。名前では立っている
        Put(d + 0x1C + 4, 1u << 16); // 立っていれば自分、いなければ根
        const auto n = Text(name);
        Link(d + 0x1C + 8, n);
        Link(d + 0x1C + 12, value);
        Put(field, 1);
        Link(field + 4, d);
    }
    std::size_t List(std::size_t value) { const auto at = Add(4); Link(at, value); return at; }
};
struct Parts { std::size_t model, material, mesh, stream, buffer, set, image, texture_reference, lut_name, shader, shader_name, member, indices; };
std::vector<std::uint8_t> Make(Parts &p, bool skeletal = true) {
    Builder b;
    b.Add(0x9C);
    std::memcpy(&b.bytes[0], "CGFX", 4);
    b.Put(8, 0x05000000);
    std::memcpy(&b.bytes[0x14], "DATA", 4);
    // 画像
    const auto texture = b.Add(0x40);
    b.Put(texture, 0x20000011);
    p.image = b.Add(0x20);
    b.Link(texture + 56, p.image);
    b.Put(p.image + 8, 64);
    b.Link(p.image + 12, b.Add(64));
    b.Dict(0x24, "picture", texture);
    // 材質
    p.material = b.Add(0x2A0);
    std::memcpy(&b.bytes[p.material + 4], "MTOB", 4);
    const auto mapper = b.Add(0x10);
    b.Link(mapper + 12, b.Add(0x10));
    b.Link(p.material + 628, mapper);
    p.texture_reference = b.Add(0x20);
    b.Put(p.texture_reference, 0x20000004);
    b.Link(mapper + 8, p.texture_reference);
    b.Link(p.texture_reference + 24, b.Text("picture"));
    p.shader = b.Add(0x20);
    b.Put(p.shader, 0x80000001);
    p.shader_name = b.Text("DefaultShader");
    b.Link(p.shader + 24, p.shader_name);
    b.Link(p.material + 644, p.shader);
    const auto lighting = b.Add(0x2C), tables = b.Add(24), item = b.Add(12), lut = b.Add(16);
    b.Link(p.material + 648, lighting);
    b.Link(lighting + 40, tables);
    b.Link(tables, item);
    b.Link(item + 8, lut);
    b.Put(lut, 0x40000000);
    b.Link(lut + 4, b.Text("Shared"));
    p.lut_name = b.Text("shine");
    b.Link(lut + 8, p.lut_name);
    // 形
    const auto shape = b.Add(0x40), primitive = b.Add(16);
    b.Put(shape, 0x10000001);
    p.set = b.Add(0x14);
    b.Put(shape + 44, 1); b.Link(shape + 48, b.List(p.set));
    const auto bones = b.Add(4);
    b.Put(p.set, 1); b.Link(p.set + 4, bones);
    b.Put(p.set + 12, 1); b.Link(p.set + 16, b.List(primitive));
    p.buffer = b.Add(0x28);
    p.indices = b.Add(8);
    b.Put(p.buffer, 5123); b.Put(p.buffer + 8, 6); b.Link(p.buffer + 12, p.indices);
    b.Put(p.indices, 1u << 16); b.Put(p.indices + 4, 2);
    b.Put(primitive, 1); b.Link(primitive + 4, b.List(p.buffer));
    b.Link(primitive + 12, b.Add(4));
    p.stream = b.Add(0x34);
    const auto part = b.Add(0x34);
    b.Put(part, 0x40000001); b.Put(part + 36, 5126); b.Put(part + 40, 3);
    b.Put(p.stream + 8, 2); b.Put(p.stream + 36, 12);
    b.Put(p.stream + 40, 1); b.Link(p.stream + 44, b.List(part));
    b.Put(p.stream, 0x40000002); b.Put(p.stream + 20, 36); b.Link(p.stream + 24, b.Add(36));
    b.Put(shape + 56, 1); b.Link(shape + 60, b.List(p.stream));
    p.mesh = b.Add(0x24);
    // モデル
    p.model = b.Add(0xE8);
    b.Put(p.model, skeletal ? Cgfx::Skeletal : Cgfx::Plain);
    std::memcpy(&b.bytes[p.model + 4], "CMDL", 4);
    b.Put(p.model + 180, 1); b.Link(p.model + 184, b.List(p.mesh));
    b.Put(p.model + 196, 1); b.Link(p.model + 200, b.List(shape));
    b.Dict(p.model + 188, "paint", p.material);
    if (skeletal) {
        const auto skeleton = b.Add(0x24);
        b.Link(p.model + 224, skeleton);
        b.Dict(skeleton + 24, "root", b.Add(16));
    }
    // アニメの一覧: 材質の値を 1 つ
    const auto group = b.Add(0x24), operation = b.Add(4);
    p.member = b.Add(0x24);
    b.Put(group, 0x80000000);
    b.Put(p.member, 0x08000000);
    b.Put(p.member + 8, 4);
    b.Put(p.member + 16, 1);
    b.Link(p.member + 28, b.Text("paint"));
    b.Dict(group + 16, "color", p.member);
    b.Put(group + 24, 1);
    b.Link(group + 28, b.List(operation));
    b.Dict(p.model + 40, "MaterialAnimation", group);
    b.Dict(0x1C, "thing", p.model);
    b.Put(0x0C, std::uint32_t(b.bytes.size()));
    return b.bytes;
}
Report Run(const std::vector<std::uint8_t> &f, bool lut = true) {
    return Check(f.data(), f.size(), [=](const char *file, const char *table) { return lut && !std::strcmp(file, "Shared") && !std::strcmp(table, "shine") ? 1 : 0; });
}
} // namespace
int main() {
    Parts p;
    const auto good = Make(p);
    const auto r = Run(good);
    assert(!r.problem && r.skeletal && r.models == 1 && r.meshes == 1 && r.materials == 1 && r.bones == 1 && r.need == Need(1, 1, 1, 1, true));
    Parts q;
    const auto plain = Make(q, false);
    assert(!Run(plain).problem && !Run(plain).skeletal);
    // 元のモデルを組み立てて測った量（確保ごとの端数を含む）を下回らない。
    assert(Need(1, 1, 1, 0, false) >= 1444 + 256 + 24 * 32 && Need(4, 1, 4, 4, true) >= 3112 + 1024 + 24 * 53);
    // 空・別の形式・どこで切れていても、読み過ぎずに断る。
    assert(Check(nullptr, 0, [](auto, auto) { return 1; }).problem);
    for (std::size_t n = 0; n < good.size(); ++n) {
        const std::vector<std::uint8_t> cut(good.begin(), good.begin() + long(n));
        assert(Run(cut).problem);
    }
    const auto broken = [&](std::size_t at, std::uint32_t v) { auto f = good; std::memcpy(&f[at], &v, 4); return Run(f).problem != nullptr; };
    assert(broken(p.model, 0x40000022) && broken(p.model + 180, 0) && broken(p.model + 224, 0)); // 種類・メッシュ無し・骨無し
    assert(broken(p.mesh + 0x18, 1) && broken(p.mesh + 0x1C, 1));                                // 番号が外
    assert(broken(p.stream + 20, 1u << 20) && broken(p.buffer + 8, 1u << 20) && broken(p.image + 8, 1u << 20)); // 中身がはみ出す
    assert(broken(p.stream + 40, 0) && broken(p.stream + 44, 0x80000004) && broken(p.indices + 4, 3)); // 最後は、無い頂点を指す面
    assert(broken(p.set + 4, 0) && broken(p.texture_reference + 24, 0));
    assert(Run(good, false).problem); // LUT が無い
    assert(broken(p.shader_name, 0x74736554) && broken(p.shader + 28, 4) && broken(p.material + 652, 1)); // 別のシェーダー
    assert(broken(p.member + 28, 0) && broken(p.member + 16, 12) && broken(p.member + 12, 1));            // アニメの一覧
    assert(broken(p.texture_reference + 28, 6));                                                          // 結び先に余計な値
    assert(Check(good.data(), good.size(), [](auto, auto) { return 2; }).player_lut && !r.player_lut);
    // どの 1 語を壊しても、読み過ぎない（範囲外の読み取りは、検査の道具で見つける）。
    for (std::size_t at = 0; at + 4 <= good.size(); at += 4) for (const std::uint32_t v : {0u, 1u, 0x7FFFFFFFu, 0xFFFFFFF0u}) broken(at, v);
    std::puts("item model: ok");
}
