// 差し替えるモデルの検査（game/item_model_check）。ゲームのデータは使わず、その場で小さなモデルを組み立てる。
#include "game/item_model_check.hpp"
#include "game/item_model_meshes.hpp"
#include "game/item_model_scale.hpp"
#include "game/item_model_stride.hpp"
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
struct Parts { std::size_t model, material, mesh, stream, buffer, set, image, texture_reference, lut_name, shader, shader_name, member, indices, part, lighting, tables, shape, bone; };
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
    p.lighting = lighting; p.tables = tables;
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
    p.shape = shape;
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
    p.part = part; b.Put(part, 0x40000001); b.Put(part + 36, 5126); b.Put(part + 40, 3);
    b.Put(p.stream + 8, 2); b.Put(p.stream + 36, 12);
    b.Put(p.stream + 40, 1); b.Link(p.stream + 44, b.List(part));
    b.Put(p.stream, 0x40000002); b.Put(p.stream + 20, 36); b.Link(p.stream + 24, b.Add(40));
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
        b.Dict(skeleton + 24, "root", p.bone = b.Add(0xD4));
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
    assert(broken(p.lighting + 40, 0) && broken(p.material + 648, 0)); // 一覧そのものが無いと、組み立てで落ちる
    assert(!broken(p.tables, 0));                                      // LUT を使わない材質は使える
    assert(broken(p.shader_name, 0x74736554) && broken(p.shader + 28, 4) && broken(p.material + 652, 1)); // 別のシェーダー
    assert(broken(p.member + 28, 0) && broken(p.member + 16, 12) && broken(p.member + 12, 1));            // アニメの一覧
    assert(broken(p.texture_reference + 28, 6));                                                          // 結び先に余計な値
    assert(Check(good.data(), good.size(), [](auto, auto) { return 2; }).player_lut && !r.player_lut);
    // 頂点の刻みが、中身をいちばん大きい型にそろえた大きさと違う物は、GPU が止まるので断る。足りなくても、余っても止まる。直せば使える。
    auto uneven = good;
    const auto put = [](std::vector<std::uint8_t> &f, std::size_t at, std::uint32_t v) { std::memcpy(&f[at], &v, 4); };
    const auto get = [](const std::vector<std::uint8_t> &f, std::size_t at) { std::uint32_t v; std::memcpy(&v, &f[at], 4); return v; };
    put(uneven, p.stream + 36, 13);
    put(uneven, p.stream + 20, 39);
    const auto from = p.stream + 24 + get(uneven, p.stream + 24);
    for (unsigned i = 0; i < 39; ++i) uneven[from + i] = std::uint8_t(i + 1);
    assert(Run(uneven).problem && Run(uneven).uneven_stride && !r.uneven_stride);
    const auto straighten = [](const std::vector<std::uint8_t> &f) {
        std::vector<std::uint8_t> out(StraightSize(f.data(), f.size()));
        if (!out.empty()) { const auto used = Straighten(f.data(), f.size(), out.data(), out.size()); assert(used && used <= out.size()); out.resize(used); }
        return out;
    };
    assert(straighten(good).empty()); // 直す物が無ければ、写しを作らない
    const auto fixed = straighten(uneven); // 余った分を詰める
    assert(!fixed.empty() && !Run(fixed).problem && get(fixed, p.stream + 36) == 12 && get(fixed, p.stream + 20) == 36 && get(fixed, 12) == fixed.size());
    const auto to = p.stream + 24 + get(fixed, p.stream + 24);
    assert(to % 16 == 0 && to >= good.size());
    for (unsigned v = 0; v < 3; ++v) for (unsigned i = 0; i < 12; ++i) assert(fixed[to + 12 * v + i] == 13 * v + i + 1);
    auto padded = good; // 型の倍数でも、4 バイト余っていれば断る
    put(padded, p.stream + 36, 16);
    put(padded, p.stream + 20, 32);
    assert(Run(padded).problem && Run(padded).uneven_stride);
    auto narrow = uneven; // 1 バイトの値を足して、中身を 13 バイトにする。足りない分に 0 を足す
    const auto at_part = (narrow.size() + 3) / 4 * 4 + 8;
    narrow.resize(at_part + 0x38);
    std::memcpy(&narrow[at_part], &good[p.part], 0x34);
    put(narrow, at_part + 4, 7);
    put(narrow, at_part + 36, 5121);
    put(narrow, at_part + 40, 1);
    put(narrow, at_part + 48, 12);
    put(narrow, at_part - 8, std::uint32_t(p.part - (at_part - 8)));
    put(narrow, at_part - 4, 4);
    put(narrow, p.stream + 40, 2);
    put(narrow, p.stream + 44, std::uint32_t(at_part - 8 - (p.stream + 44)));
    put(narrow, 12, std::uint32_t(narrow.size()));
    assert(Run(narrow).problem && Run(narrow).uneven_stride);
    const auto wide = straighten(narrow);
    assert(!wide.empty() && !Run(wide).problem && get(wide, p.stream + 36) == 16 && get(wide, p.stream + 20) == 48);
    const auto wide_at = p.stream + 24 + get(wide, p.stream + 24);
    for (unsigned v = 0; v < 3; ++v) for (unsigned i = 0; i < 16; ++i) assert(wide[wide_at + 16 * v + i] == (i < 13 ? 13 * v + i + 1 : 0)); // 値はそのまま、末尾に 0
    put(narrow, at_part + 48, 14); // 値と値の間が空いている物は、直さずに断る
    assert(Run(narrow).problem && !Run(narrow).uneven_stride && straighten(narrow).empty());
    auto over = good; // 中身が 1 頂点からはみ出す物も
    put(over, p.stream + 36, 8);
    assert(Run(over).problem && straighten(over).empty());
    for (std::size_t at = 16; at < good.size(); ++at) assert(fixed[at] == uneven[at] || (at >= p.stream + 20 && at < p.stream + 40)); // ほかは変えない
    assert(straighten(fixed).empty());
    auto shifted = good; // 頂点の中のずれが半端な物は、直さずに断る
    put(shifted, p.part + 48, 2);
    assert(Run(shifted).problem && !Run(shifted).uneven_stride && straighten(shifted).empty());
    // こわれた物・途中で切れた物を直そうとしても、読み過ぎも書き過ぎもしない。
    for (std::size_t n = 0; n < uneven.size(); ++n) straighten({uneven.begin(), uneven.begin() + long(n)});
    for (std::size_t at = 0; at + 4 <= uneven.size(); at += 4) for (const std::uint32_t v : {0u, 1u, 3u, 0x7FFFFFFFu, 0xFFFFFFF0u}) { auto f = uneven; put(f, at, v); straighten(f); }
    // モデル全体の拡大を、頂点と骨へ移す。整数の頂点は倍率だけを変える（値に掛けると桁があふれる）。
    const auto number = [](const std::vector<std::uint8_t> &f, std::size_t at) { float v; std::memcpy(&v, &f[at], 4); return v; };
    const auto real = [](std::vector<std::uint8_t> &f, std::size_t at, float v) { std::memcpy(&f[at], &v, 4); };
    const auto sized = [&](std::uint32_t type, float x, float y, float z) {
        auto f = good;
        put(f, p.part + 36, type);
        if (type == 5122) { put(f, p.stream + 36, 6); put(f, p.stream + 20, 18); }
        real(f, p.part + 44, 0.5f);
        real(f, p.shape + 32, 2);
        real(f, p.bone + 0x38 + 8, 30);
        real(f, p.bone + 0x44 + 44, 30);
        real(f, p.bone + 0xA4 + 44, -30);
        real(f, p.bone + 0xA4, 1);
        for (unsigned i = 0; i < 9; ++i) real(f, p.stream + 24 + get(f, p.stream + 24) + 4 * i, float(i));
        real(f, p.model + 0x30, x); real(f, p.model + 0x34, y); real(f, p.model + 0x38, z);
        return f;
    };
    const auto vertex = p.stream + 24 + get(good, p.stream + 24);
    for (const std::uint32_t type : {5126u, 5122u}) {
        auto f = sized(type, 3, 3, 3);
        const auto before = f;
        assert(!Run(f).problem && MoveScale(f.data(), f.size()) == ScaleResult::Moved && !Run(f).problem);
        for (unsigned i = 0; i < 3; ++i) assert(number(f, p.model + 0x30 + 4 * i) == 1);
        assert(number(f, p.shape + 32) == 6 && number(f, p.bone + 0x40) == 90 && number(f, p.bone + 0x44 + 44) == 90 && number(f, p.bone + 0xA4 + 44) == -90 && number(f, p.bone + 0xA4) == 1);
        const bool floats = type == 5126;
        assert(number(f, p.part + 44) == (floats ? 0.5f : 1.5f));
        for (unsigned i = 0; i < 36; ++i) if (!floats) assert(f[vertex + i] == before[vertex + i]);
        for (unsigned i = 0; i < 9; ++i) if (floats) assert(number(f, vertex + 4 * i) == 3 * float(i));
        const auto once = f;
        assert(MoveScale(f.data(), f.size()) == ScaleResult::None && f == once); // 2 回目は何もしない
    }
    for (const auto &f : {sized(5122, 1, 1, 1), sized(5122, 0, 0, 0), sized(5122, 1e9f, 1e9f, 1e9f), sized(5122, std::nanf(""), 1, 1)}) { auto g = f; assert(MoveScale(g.data(), g.size()) == ScaleResult::None && g == f); }
    { const auto f = sized(5122, 2, 3, 2); auto g = f; assert(MoveScale(g.data(), g.size()) == ScaleResult::Uneven && g == f); }
    const auto big = sized(5126, 3, 3, 3);
    for (std::size_t n = 0; n < big.size(); ++n) { std::vector<std::uint8_t> f(big.begin(), big.begin() + long(n)); MoveScale(f.data(), f.size()); }
    for (std::size_t at = 0; at + 4 <= big.size(); at += 4) for (const std::uint32_t v : {0u, 1u, 0x7FFFFFFFu, 0xFFFFFFF0u}) { auto f = big; put(f, at, v); MoveScale(f.data(), f.size()); }
    // 無くなったメッシュの表示の項目は、そのままだと断る。1 つ目のメッシュに付け替えれば使える。
    auto missing = good;
    put(missing, p.member, 0x01000000);
    put(missing, p.member + 8, 0x24);
    put(missing, p.member + 16, 7);
    put(missing, p.member + 28, 0);
    assert(!Run(missing).problem && TieMissingMeshes(missing.data(), missing.size()) == 0); // ある物は変えない
    const auto present = missing;
    put(missing, p.member + 28, 1);
    assert(Run(missing).problem && TieMissingMeshes(missing.data(), missing.size()) == 1 && missing == present && !Run(missing).problem);
    auto untouched = good; // ほかの種類の項目は、名前への相対なので触らない
    assert(TieMissingMeshes(untouched.data(), untouched.size()) == 0 && untouched == good);
    put(missing, p.member + 28, 1);
    for (std::size_t n = 0; n < missing.size(); ++n) { std::vector<std::uint8_t> f(missing.begin(), missing.begin() + long(n)); TieMissingMeshes(f.data(), f.size()); }
    for (std::size_t at = 0; at + 4 <= missing.size(); at += 4) for (const std::uint32_t v : {0u, 1u, 0x7FFFFFFFu, 0xFFFFFFF0u}) { auto f = missing; put(f, at, v); TieMissingMeshes(f.data(), f.size()); }
    // どの 1 語を壊しても、読み過ぎない（範囲外の読み取りは、検査の道具で見つける）。
    for (std::size_t at = 0; at + 4 <= good.size(); at += 4) for (const std::uint32_t v : {0u, 1u, 0x7FFFFFFFu, 0xFFFFFFF0u}) broken(at, v);
    std::puts("item model: ok");
}
