#include "world/scene_resources.hpp"
#include "world/instanced_draw.hpp"
#include "world/fgobj_draw_hook.hpp"
#include "world/unit_cursor.hpp"
#include "world/material_tint.hpp"
#include "game/draw_slots.hpp"
#include "game/scene_native.hpp"
#include "game/scene_build.hpp"
#include "game/fgobj_ground.hpp"
#include "game/fgobj_tint.hpp"
#include <utility>
#include "game/memory.hpp"
#include "core/frame.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using namespace gohan;
namespace {
struct Resource : game::scene::Backend {
    game::scene::Identity identity{this, this, 0};
    game::heap::Room room{1000000, 1000000, true};
    int result = 0;
    unsigned loads = 0, creates = 0, destroys = 0, waits = 0;
    bool allocation = true, cgfx = true, model = true, build = true;
    std::uint32_t bytes = 0, tag = 0x40000092u;
    std::vector<std::string> trace;
    game::scene::Identity Current() override { return identity; }
    game::heap::Room Room() override { return room; }
    bool Create(const game::scene::Plan &, std::uint32_t n) override { ++creates; bytes = n; return allocation; }
    int Load(std::size_t) override { ++loads; return result; }
    bool Setup(std::size_t) override { return game::scene::IsCgfx(cgfx ? "CGFX" : "bad!", 4); }
    bool Find(const game::scene::Plan &p) override { return model && game::scene::AcceptsModel(p.kind, tag); }
    bool Build() override { return build; }
    void Destroy() override {
        ++destroys;
        game::scene::ReleaseInOrder([&] { trace.push_back("instance"); },
            [&] { trace.push_back("holder"); }, [&] { trace.push_back("heap"); });
    }
    void Wait() override { ++waits; }
};
game::scene::Plan Plan() {
    game::scene::Plan p;
    p.files = {{"a.bcres", 1000}}; p.model = "model";
    p.instance_bytes = 2000; p.reserve_bytes = 3000;
    return p;
}
void Resources() {
    using S = world::SceneResources;
    for (auto policy : {S::Shortage::Stop, S::Shortage::Retry}) {
        Resource b; S s(b); b.room.free_bytes = 10;
        assert(s.Start(Plan(), policy)); s.Step();
        assert(b.creates == 0 && s.Failure() == S::Error::Space);
        if (policy == S::Shortage::Stop) assert(s.State() == S::Stage::Failed);
        else {
            b.room.free_bytes = 1000000; b.room.contiguous_bytes = 20;
            s.Step(); assert(b.creates == 0);
            b.room.contiguous_bytes = 1000000; s.Step();
            assert(b.creates == 1 && b.bytes == 17884);
        }
    }
    // 上限回数で打ち切らず、取り消し後も現在の1本だけを待つ。
    for (unsigned reason = 0; reason < 4; ++reason) {
        Resource b; S s(b); assert(s.Start(Plan(), S::Shortage::Retry));
        s.Step();
        for (unsigned i = 0; i < 150; ++i) s.Step();
        assert(b.loads == 150 && b.destroys == 0 && s.Loading());
        if (reason == 0) s.Cancel();
        if (reason == 1) ++b.identity.room;
        if (reason == 2) b.identity.resource = nullptr;
        if (reason == 3) assert(!s.Shutdown(2));
        s.Step(); assert(b.destroys == 0);
        b.result = 1; s.Step();
        assert(s.State() == S::Stage::Off && b.destroys == 1);
        assert((b.trace == std::vector<std::string>{"instance", "holder", "heap"}));
    }
    {
        Resource b; S s(b); assert(s.Start(Plan(), S::Shortage::Retry));
        s.Step(); s.Step();
        assert(!s.Shutdown(3) && b.waits == 3 && b.destroys == 0 && s.ParentBytes() > 0);
        b.result = 1;
        assert(s.Shutdown(3) && b.destroys == 1 && s.ParentBytes() == 0);
    }
    for (unsigned failure = 0; failure < 5; ++failure) {
        Resource b; b.result = 1;
        if (failure == 0) b.allocation = false;
        if (failure == 1) b.cgfx = false;
        if (failure == 2) b.model = false;
        if (failure == 3) b.tag = 0x40000012;
        if (failure == 4) b.build = false;
        S s(b); assert(s.Start(Plan(), S::Shortage::Stop));
        for (unsigned i = 0; i < 7; ++i) s.Step();
        assert(s.State() == S::Stage::Failed && b.destroys == 1);
    }
    {
        Resource b; b.result = 1; b.tag = 0x40000012;
        auto p = Plan(); p.kind = game::scene::ModelKind::ModelOrSkeletal;
        p.files.push_back({"b.bcres", 2000});
        S s(b); assert(s.Start(p, S::Shortage::Stop));
        for (unsigned i = 0; i < 9; ++i) s.Step();
        assert(s.State() == S::Stage::Ready && b.loads == 2);
        ++b.identity.room; s.Step(); assert(b.destroys == 1);
    }
    assert(!game::scene::IsCgfx("CGFX", 3));
    assert(!game::scene::AcceptsModel(game::scene::ModelKind::ModelOrSkeletal, 123));
}
void Tint() {
    using namespace game::material;
    std::array<std::uint32_t, 181> material{};
    Tev tev{};
    for (unsigned i = 0; i < 6; ++i) {
        tev[11 + 7 * i + 1] = 0x0FFF000F; tev[11 + 7 * i + 2] = 100 + i;
    }
    material.fill(0xFFFFFFFF); material[82] = 1u << 16; material[70] = 3;
    auto old_material = material; const auto old_tev = tev;
    View v{&tev, material.data() + 9, material.data() + 178,
        material.data() + 75, material.data() + 82, material.data() + 84, material.data() + 180, true};
    world::MaterialTint tint;
    // 不透明でも半透明でも、最終段の補間と Constant5 だけ。ブレンド・深度・読み込みフラグには触らない。
    for (const std::uint32_t blend : {1u << 16, (6u << 16) | (7u << 20)}) {
        material[82] = blend;
        old_material = material;
        assert(tint.Push(v, {0x000000FF, 128}));
        assert(tev[46] == 5 && (tev[47] & 65535) == 0xEFE && (tev[50] & 65535) == 4);
        assert(material[63] == (0x000000FFu | 128u << 24));
        assert(material[82] == blend && material[70] == 3 && material[75] == old_material[75] &&
            material[84] == old_material[84] && material[180] == old_material[180]);
        assert(!tint.Push(v, {}));
        tint.Restore(); assert(material == old_material && tev == old_tev);
    }
    v.lut_valid = false;
    assert(!tint.Push(v, {})); assert(tev == old_tev && material == old_material);
    v.lut_valid = true;
    {
        tev[10] = 128;
        Tev copy{};
        assert(CopyTev(v, copy));
        assert(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&copy) + 40 + copy[10]) ==
            static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&tev) + 40 + tev[10]));
        tev[10] = 0;
        assert(CopyTev(v, copy) && copy[10] == 0);
        v.lut_valid = false; assert(!CopyTev(v, copy)); v.lut_valid = true;
    }
    // 最終段が使用済みなら空き段を詰め、各位置のヘッダは保つ。
    auto compact = tev; compact[50] = 1; compact[57] = 0;
    const auto plan = Prepare(compact, std::span<const std::uint32_t, 55>(v.palette, 55));
    assert(plan == Plan::Compact);
    for (unsigned i = 0; i < 6; ++i) assert(compact[11 + 7 * i + 2] == 100 + i);
    // 全段使用なら最終段を積和にし、Constant5 は前乗算。戻すと元どおり。
    for (unsigned i = 0; i < 6; ++i) tev[11 + 7 * i + 4] = 1;
    const auto full = tev;
    assert(tint.Push(v, {0x000000FF, 128}));
    assert((tev[50] & 65535) == 8 && material[63] == (0x00000080u | 128u << 24));
    tint.Restore(); assert(tev == full && material == old_material);
    auto replace = tev;
    assert(Prepare(replace, std::span<const std::uint32_t, 55>(v.palette, 55)) == Plan::Replace);
    assert((replace[50] & 65535) == 8);
    // 全段使用（積和）では薄くできない: 何も書かない。
    assert(!tint.Push(v, {0x000000FF, 128}, 90)); assert(tev == full && material == old_material);
    // 薄さ: 段 4 が素通しなら「アルファ = 前段 × Constant4 のアルファ」にし、Constant4 に濃さを書く。
    for (unsigned i = 0; i < 6; ++i) { tev[11 + 7 * i + 1] = 0x0FFF000F; tev[11 + 7 * i + 3] = 0; tev[11 + 7 * i + 4] = 0; }
    tev[11 + 7 * 4 + 1] = 0x0E1F0E1F;
    const auto thin = tev;
    assert(tint.Push(v, {0x000000FF, 128}, 90, true));
    assert(tev[39] == 4 && tev[40] == 0x00EF000Fu && tev[42] == 0 && tev[43] == 0x00010000u && tev[45] == 0 && tev[41] == 104);
    assert(material[62] == 90u << 24 && material[63] == (0x000000FFu | 128u << 24) && material[180] == 0);
    tint.Restore(); assert(tev == thin && material == old_material);
    // 段 4 が素通しの形でなければ薄くできない。普通の描き方は今までどおり段 4 にも Constant4 にも触れない。
    tev[11 + 7 * 4 + 1] = 0x0FFF000F;
    const auto plain = tev;
    assert(!tint.Push(v, {0x000000FF, 128}, 90)); assert(tev == plain && material == old_material);
    assert(tint.Push(v, {0x000000FF, 128}));
    assert(tev[40] == 0x0FFF000Fu && material[62] == old_material[62] && material[180] == old_material[180]);
    tint.Restore();
    // 印: 全段を「定数をそのまま」にし、ブレンドを SRC_A / 1 − SRC_A、読み込みとフラグメントの鍵を 0 に。戻すと元どおり。
    world::MaterialTint mark;
    assert(mark.PushMark(v, 0x00FFFFFF, 50));
    for (unsigned i = 0; i < 6; ++i) {
        const auto *s = tev.data() + 11 + 7 * i;
        assert(s[0] == 5 && s[1] == (i ? 0x000F000Fu : 0x000E000Eu) && s[3] == 0 && s[4] == 0 && s[6] == 0 && s[2] == 100 + i);
    }
    assert(material[63] == (50u << 24 | 0x00FFFFFFu) && material[75] == 0 && material[180] == 0 && material[178] == 0);
    assert(material[82] == ((6u << 16) | (7u << 20) | (1u << 24) | (7u << 28)));
    mark.Restore(); assert(tev == plain && material == old_material);
    auto no_fragment = v; no_fragment.fb_read = nullptr;
    assert(!mark.PushMark(no_fragment, 0x00FFFFFF, 50) && tev == plain && material == old_material);
}
void MatrixCache() {
    std::map<std::uintptr_t, std::uint32_t> words{{0x1008, 0x2000}, {0x201C, 99}};
    unsigned writes = 0, reads = 0;
    auto read = [&](std::uintptr_t a) { ++reads; assert(a == 0x1008); return words.at(a); };
    auto readable = [](std::uintptr_t a, std::size_t n) {
        return (a == 0x1000 && n == 12) || (a == 0x2000 && n == 32);
    };
    auto write = [&](std::uintptr_t a, std::uint32_t v) { assert(a == 0x201C && v == 0); words.at(a) = v; ++writes; };
    for (unsigned i = 0; i < 9; ++i) {
        words[0x201C] = 99;
        game::instance::ResetCache(0x1000, read, readable, write);
        assert(words[0x201C] == 0);
    }
    assert(writes == 9);
    words[0x1008] = 0x3F800000;
    game::instance::ResetCache(0x1000, read, readable, write);
    assert(writes == 9);
    const auto before = reads;
    game::instance::ResetCache(0, read, readable, write);
    assert(reads == before && writes == 9);
}
struct Drawer : game::instance::Backend {
    unsigned prepared = 0, resets = 0, meshes = 0;
    bool cleared = false;
    bool Prepare(std::uintptr_t, const game::instance::Matrix &) override { ++prepared; cleared = false; return prepared < 4; }
    void ResetMatrixCache(std::uintptr_t) override { cleared = true; ++resets; }
    void Meshes(std::uintptr_t) override { assert(cleared); cleared = false; ++meshes; }
};
void DrawInstances() {
    Drawer b; world::InstancedDraw draw(b);
    std::array<game::instance::Matrix, 9> matrices{};
    assert(draw.Draw(1, matrices) == 3 && b.meshes == 3 && b.resets == 4);
    assert(draw.Draw(1, {}) == 0 && b.resets == 5);
}
std::uintptr_t first = 10, second = 20;
int node, scene_token;
bool available = true;
std::vector<int> calls;
void OriginalFirst(std::uintptr_t, std::uintptr_t) { calls.push_back(2); }
void OriginalSecond(std::uintptr_t, std::uintptr_t) { calls.push_back(5); }
void Client(std::uintptr_t, void *data) { calls.push_back(*static_cast<int *>(data)); }
template<std::size_t> void Idle() {}
template<std::size_t... I> void FillFrames(std::index_sequence<I...>) {
    (core::frame::Global().Add(Idle<I>), ...);
}
void Hook() {
    using P = game::draw::Pair;
    P p;
    game::draw::Slots slots{&first, &second, &node, &scene_token};
    first = 10; second = 99;
    assert(!p.Install(slots, 10, 20, 30, 40) && first == 10 && second == 99);
    second = 20; assert(p.Install(slots, 10, 20, 30, 40));
    first = 99; assert(!p.Restore() && first == 99 && second == 20);
    first = 30; assert(p.Restore() && first == 10 && second == 20);
    assert(p.Install(slots, 10, 20, 30, 40));
    p.Abandon(); // 場面が消えた後は古い欄を復元しない。
    assert(p.Restore() && first == 30 && second == 40);
    using H = world::FgobjDrawHook;
    first = reinterpret_cast<std::uintptr_t>(&OriginalFirst);
    second = reinterpret_cast<std::uintptr_t>(&OriginalSecond);
    assert(H::Feature().Wire());
    int a = 1, b = 3, c = 4;
    available = false; assert(!H::Add(&a, H::Where::Before, Client, &a));
    available = true;
    // Dispatcher が満杯なら Install 済みの欄を必ず戻す。
    FillFrames(std::make_index_sequence<core::limits::FrameSteps>{});
    assert(!H::Add(&a, H::Where::Before, Client, &a));
    assert(first == reinterpret_cast<std::uintptr_t>(&OriginalFirst));
    assert(second == reinterpret_cast<std::uintptr_t>(&OriginalSecond));
    core::frame::Global().Reset();
    // 先に他者が包んだ欄には入れない。
    first = 99;
    assert(!H::Add(&a, H::Where::Before, Client, &a) && first == 99);
    first = reinterpret_cast<std::uintptr_t>(&OriginalFirst);
    assert(H::Add(&a, H::Where::Before, Client, &a));
    assert(H::Add(&b, H::Where::After, Client, &b));
    assert(H::Add(&c, H::Where::BeforeLayer1, Client, &c));
    reinterpret_cast<game::draw::Callback>(first)(0, 0);
    reinterpret_cast<game::draw::Callback>(second)(0, 0);
    assert((calls == std::vector<int>{1, 2, 3, 4, 5}));
    // OverGround の登録があるフレームだけ、マイデザインを先に描いてから配る（0 = DrawGroundFirst）。
    int g = 8; calls.clear();
    assert(H::Add(&g, H::Where::OverGround, Client, &g));
    reinterpret_cast<game::draw::Callback>(first)(0, 0);
    assert((calls == std::vector<int>{0, 8, 1, 2, 3}));
    H::Remove(&g); calls.clear();
    reinterpret_cast<game::draw::Callback>(first)(0, 0);
    assert((calls == std::vector<int>{1, 2, 3}));
    int d = 6, e = 7;
    assert(H::Add(&d, H::Where::Before, Client, &d));
    const auto wrapped0 = first, wrapped1 = second;
    assert(!H::Add(&e, H::Where::Before, Client, &e));
    assert(first == wrapped0 && second == wrapped1);
    // 後から他者が包み、こちらが先に外れる。相手の欄を壊さず、
    // 相手がこちらのラッパーを戻した次のフレームで原状へ戻す。
    first = 99; second = 98;
    H::Remove(&d);
    H::Remove(&b); H::Remove(&a); H::Remove(&c);
    assert(first == 99 && second == 98);
    first = wrapped0; second = wrapped1;
    core::frame::Global().Dispatch();
    assert(first == reinterpret_cast<std::uintptr_t>(&OriginalFirst));
    assert(second == reinterpret_cast<std::uintptr_t>(&OriginalSecond));
    H::Feature().Shutdown();
    core::frame::Global().Reset();
}
std::map<std::uintptr_t, std::vector<unsigned char>> memory;
unsigned queries = 0;
bool Query(std::uintptr_t address, game::memory::Region &r) {
    ++queries;
    r = {address & ~std::uintptr_t(4095), 4096, address != 0x3F800000 && address < 0x10000000};
    return true;
}
bool Copy(std::uintptr_t address, void *out, std::size_t size) {
    for (const auto &[base, bytes] : memory) if (address >= base && address - base <= bytes.size() &&
        size <= bytes.size() - (address - base)) {
        std::memcpy(out, bytes.data() + (address - base), size); return true;
    }
    return false;
}
void Put(std::uintptr_t a, std::uint32_t value) {
    memory[a].resize(4); std::memcpy(memory[a].data(), &value, 4);
}
void ReadMemory() {
    game::memory::Reader reader({Query, Copy});
    assert(reader.Readable(0x8001000, 8)); const auto before = queries;
    assert(reader.Readable(0x8001004, 4) && queries == before);
    assert(reader.Readable(0x8001FFE, 4) && queries == before + 1);
    assert(!reader.Readable(0x3F800000, 4));
    reader.BeginFrame(); assert(reader.Readable(0x8001000, 4) && queries == before + 3);
    Put(0x8001000, 0x400104); Put(0x400100, 0x400200); Put(0x400204, 0x400300);
    const char name[] = "N2nw3gfx8MaterialE";
    memory[0x400300] = std::vector<unsigned char>(name, name + sizeof(name));
    assert(reader.IsClass(0x8001000, name));
    assert(!reader.IsClass(0x8001000, "other"));
    assert(!reader.IsClass(0x3F800000, name));
    for (unsigned i = 0; i < core::limits::ReadableRegions + 10; ++i) assert(reader.Readable(0x8010000 + i * 4096, 4));
    assert(reader.Readable(0x8001000, 4));
}
void CursorBuild() {
    unsigned calls = 0;
    int a, h, r, allocator;
    auto build = [&](void *aa, void *hh, void *rr, void *heap, char cache) {
        assert(aa == &a && hh == &h && rr == &r && heap == &allocator && cache == 0);
        return ++calls == 1 ? 1 : 0;
    };
    assert(game::scene::BuildCursorAnimation(build, &a, &h, &r, &allocator));
    assert(!game::scene::BuildCursorAnimation(build, &a, &h, &r, &allocator) && calls == 2);
    // 旧版と同じ最大16材質。読めない frag は飛ばし、型違いで止める。
    for (unsigned mode = 0; mode < 4; ++mode) {
        std::map<std::uintptr_t, std::uint32_t> words{{0x1164, 0x2000}};
        for (unsigned i = 0; i < 17; ++i) {
            words[0x2000 + 4 * i] = 0x3000 + i * 0x1000;
            words[0x3050 + i * 0x1000] = 0x20000 + i * 0x1000;
            words[0x20000 + i * 0x1000 + 280] = 7;
            words[0x20000 + i * 0x1000 + 720] = 123;
        }
        unsigned writes = 0;
        auto read = [&](std::uintptr_t address) { return words.at(address); };
        auto readable = [&](std::uintptr_t address, std::size_t size) {
            if (address == 0x1164) return size == 4;
            if (address == 0x2000) return mode != 1 && size == 64;
            if (address >= 0x20000) return !(mode == 2 && address == 0x21000) && size == 724;
            return size == 4;
        };
        auto material = [&](std::uintptr_t address) { return mode != 3 || address != 0x5000; };
        auto write = [&](std::uintptr_t address, std::uint32_t value) { words.at(address) = value; ++writes; };
        game::scene::DisableCursorDepthWrite(0x1000, read, readable, material, write);
        assert(writes == (mode == 1 ? 0 : mode == 2 ? 30 : mode == 3 ? 4 : 32));
        assert(words.at(0x30000 + 280) == 7 && words.at(0x30000 + 720) == 123);
        if (mode != 1) assert(words.at(0x20000 + 280) == 5 && words.at(0x20000 + 720) == 0);
    }
}
// 一覧 0x1000、ノード 0x2000 + 0x100*i、物体 0x8000 + 0x100*i。items の 0x9D がマイデザイン。
struct GroundList {
    std::map<std::uintptr_t, std::uint32_t> w;
    std::uintptr_t bad = 0;
    explicit GroundList(std::vector<std::uint16_t> items) {
        const unsigned n = unsigned(items.size());
        w[0x1000 + 4] = n ? 0x2000 : 0; w[0x1000 + 8] = n ? 0x2000 + 0x100 * (n - 1) : 0;
        for (unsigned i = 0; i < n; ++i) {
            const std::uintptr_t node = 0x2000 + 0x100 * i;
            w[node + 4] = i ? node - 0x100 : 0; w[node + 8] = i + 1 < n ? node + 0x100 : 0;
            w[node + 12] = 0x8000 + 0x100 * i; w[0x8000 + 0x100 * i + 100] = items[i];
        }
    }
    unsigned Move(std::uint32_t *own) {
        return game::fgobj::MoveMyDesigns(0x1000, own, [&](std::uintptr_t a) { return w.at(a); },
            [&](std::uintptr_t a) { return std::uint16_t(w.at(a)); },
            [&](std::uintptr_t a, std::uintptr_t v) { w[a] = std::uint32_t(v); },
            [&](std::uintptr_t p) { return p >= 0x1000 && p < 0x10000 && !(p & 3) && p != bad; });
    }
    // 先頭から辿った番地の並び。逆向きのつながりも確かめる。
    std::vector<std::uintptr_t> Walk(std::uintptr_t first, std::uintptr_t last) {
        std::vector<std::uintptr_t> out;
        std::uintptr_t prev = 0;
        for (std::uintptr_t n = first; n; n = w.at(n + 8)) { assert(w.at(n + 4) == prev); out.push_back(n); prev = n; }
        assert(prev == last);
        return out;
    }
};
void Ground() {
    using V = std::vector<std::uintptr_t>;
    {
        GroundList g({0x9D, 1, 0x809D, 0x9D, 2});
        std::uint32_t own[3] = {9, 9, 9};
        assert(g.Move(own) == 3);
        assert((g.Walk(g.w[0x1004], g.w[0x1008]) == V{0x2100, 0x2400}));
        assert((g.Walk(own[1], own[2]) == V{0x2000, 0x2200, 0x2300}));
    }
    {
        GroundList g({1, 2});
        std::uint32_t own[3] = {9, 9, 9};
        assert(g.Move(own) == 0 && own[1] == 0 && own[2] == 0);
        assert((g.Walk(g.w[0x1004], g.w[0x1008]) == V{0x2000, 0x2100}));
    }
    {
        GroundList g({0x9D, 1, 0x9D, 0x9D});
        g.bad = 0x2200;  // 3 番目で辿るのをやめる。それまでに移した分は own に残る。
        std::uint32_t own[3] = {};
        assert(g.Move(own) == 1);
        assert((g.Walk(own[1], own[2]) == V{0x2000}));
        assert(g.w[0x1004] == 0x2100 && g.w.at(0x2100 + 4) == 0);
    }
    {
        // 移す物の次が壊れている。外さず、どこにも書かずにやめる。
        GroundList g({1, 0x9D, 2});
        g.w[0x2100 + 8] = 0x3F800000;
        const auto before = g.w;
        std::uint32_t own[3] = {};
        assert(g.Move(own) == 0 && own[1] == 0);
        assert(g.w == before);
    }
}
void Ownership() {
    world::UnitCursor::Ownership o;
    int a, b;
    assert(!o.Acquire(nullptr));
    assert(o.Acquire(&a) && o.Acquire(&a) && !o.Acquire(&b));
    assert(!o.Release(&b) && o.Is(&a));
    assert(o.Release(&a) && !o.Get() && o.Acquire(&b));
}
}
namespace gohan::game::draw {
Slots CurrentSlots() { return available ? Slots{&first, &second, &node, &scene_token} : Slots{}; }
void DrawGroundFirst(std::uintptr_t, std::uintptr_t) { calls.push_back(0); }
Callback Original0() { return OriginalFirst; }
Callback Original1() { return OriginalSecond; }
bool Wire() { return true; }
void Unwire() {}
void Suspend() {}
void Resume() {}
}
// 物体ごとの色付けのゲーム側の代役（表の差し替えの規則は fgobj_tint.hpp の物を直接試す）。
namespace {
const std::uint8_t *tint_map = nullptr;
bool tint_refuse = false;
unsigned tint_clears = 0;
}
namespace gohan::game::fgobj_tint {
bool Set(const std::uint8_t *kinds, const Style (&)[3]) { if (tint_refuse) return false; tint_map = kinds; return true; }
void Clear() { tint_map = nullptr; ++tint_clears; }
}
namespace {
void FgobjTint() {
    using namespace game::fgobj_tint;
    constexpr std::uintptr_t O0 = 0x58F6B8, O1 = 0x58FA78, W0 = 0x100, W1 = 0x200, Other = 0x300;
    Entry table[2] = {{O0, 0}, {O1, 0}};
    assert(InstallTable(table, O0, O1, W0, W1) && table[0].fn == W0 && table[1].fn == W1);
    assert(InstallTable(table, O0, O1, W0, W1)); // 2 回目も同じ
    RemoveTable(table, O0, O1, W0, W1);
    assert(table[0].fn == O0 && table[1].fn == O1);
    // ほかの改造が書き換えていたら触らない。
    table[1].fn = Other;
    assert(!InstallTable(table, O0, O1, W0, W1) && table[0].fn == O0 && table[1].fn == Other);
    table[1] = {O1, 4};
    assert(!InstallTable(table, O0, O1, W0, W1) && table[0].fn == O0);
    // 包んだ後に上から包まれたら、その位置は戻さない。
    table[1] = {O1, 0};
    assert(InstallTable(table, O0, O1, W0, W1));
    table[0].fn = Other;
    RemoveTable(table, O0, O1, W0, W1);
    assert(table[0].fn == Other && table[1].fn == O1);
    // 登録: 持ち主は 1 つ。外すと表を戻す。
    using H = world::FgobjDrawHook;
    assert(H::Feature().Wire());
    static std::uint8_t kinds[TilesX * TilesY]{};
    const H::Colour colours[3] = {{0x004040FF, 150}, {0x00FF6020, 80}, {0x00FFFFFF, 40}};
    int a, b;
    assert(H::Tint(&a, kinds, colours) && tint_map == kinds);
    assert(!H::Tint(&b, kinds, colours));
    H::ClearTint(&b);
    assert(tint_map == kinds);
    H::ClearTint(&a);
    assert(!tint_map && tint_clears == 1);
    tint_refuse = true;
    assert(!H::Tint(&a, kinds, colours));
    tint_refuse = false;
    assert(H::Tint(&b, kinds, colours));
    H::Feature().Shutdown(); // 終了の時は外す
    assert(!tint_map && tint_clears == 2);
}
unsigned native_creates = 0, native_destroys = 0;
bool native_diagonal = false;
int native_load = 1;
game::scene::Native *pending_native = nullptr;
}
namespace gohan::game::scene {
// 実際の UnitCursor の Session を動かし、ゲーム側だけを代役にする。
struct Native::State { Plan plan; };
Identity Native::Current() { return {&node, &scene_token, 0}; }
heap::Room Native::Room() { return {1000000, 1000000, true}; }
bool Native::Create(const Plan &p, std::uint32_t) {
    assert(!state_); state_ = new State{p}; ++native_creates; native_diagonal = p.cursor_diagonal; pending_native = this; return true;
}
int Native::Load(std::size_t) {
    assert(state_ && state_->plan.files[0].path == "Ftr/Chip/UnitCursor.bcres");
    assert(state_->plan.bodies == MaxBodies); // 普通・薄い 3 種・印で体を分ける
    return native_load;
}
bool Native::Use(unsigned body) { return state_ && body < state_->plan.bodies; }
bool Native::Has(unsigned body) const { return state_ && body < state_->plan.bodies; }
bool Native::Setup(std::size_t) { return true; }
bool Native::Find(const Plan &) { return true; }
bool Native::Build() { return true; }
void Native::Destroy() {
    assert(state_); delete state_; state_ = nullptr; ++native_destroys;
}
void Native::Wait() {}
bool Native::Prepare(std::uintptr_t, const instance::Matrix &) { return true; }
void Native::ResetMatrixCache(std::uintptr_t) {}
void Native::Meshes(std::uintptr_t) {}
bool Native::Material(material::View &) { return false; }
void Native::Animate() {}
bool Native::Submit(const instance::Matrix &) { return true; }
bool Native::PositionMatrix(const std::array<float, 3> &, instance::Matrix &) { return true; }
void Native::Pause() {}
void Native::Resume() {}
}
namespace {
void CursorLifetime() {
    using C = world::UnitCursor;
    using H = world::FgobjDrawHook;
    first = reinterpret_cast<std::uintptr_t>(&OriginalFirst);
    second = reinterpret_cast<std::uintptr_t>(&OriginalSecond);
    available = true;
    assert(H::Feature().Wire() && C::Feature().Wire());
    int owner;
    std::array<C::Position, 1> positions{};
    assert(C::Acquire(&owner) && C::Desired(&owner, true, positions, {}, true));
    for (unsigned i = 0; i < 8; ++i) core::frame::Global().Dispatch();
    assert(native_creates == 1 && native_destroys == 0);
    assert(C::Status().stage == static_cast<unsigned>(world::SceneResources::Stage::Ready));
    // マイデザインの上に出す指定なら、先にマイデザインを描かせてからカーソルを描く。
    calls.clear();
    reinterpret_cast<game::draw::Callback>(first)(0, 0);
    assert((calls == std::vector<int>{0, 2}));
    assert(C::Release(&owner));
    for (unsigned i = 0; i < 3; ++i) {
        core::frame::Global().Dispatch();
        assert(native_destroys == 0 && C::Status().parent_bytes > 0);
    }
    core::frame::Global().Dispatch();
    assert(native_destroys == 1 && C::Status().parent_bytes == 0);
    // 縞の向きを替えると、4 フレーム待って返してから組み直す。大きさは組み直さない。持ち主が替わると元へ戻る。
    assert(C::Acquire(&owner) && C::Desired(&owner, true, positions, {}));
    for (unsigned i = 0; i < 8; ++i) core::frame::Global().Dispatch();
    assert(native_creates == 2 && native_diagonal);
    assert(C::Shape(&owner, 2, true) && !C::Shape(&positions, 1, true) && !C::Shape(&owner, 0, true));
    for (unsigned i = 0; i < 8; ++i) core::frame::Global().Dispatch();
    assert(native_creates == 2 && native_destroys == 1);
    assert(C::Shape(&owner, 1, false));
    for (unsigned i = 0; i < 16; ++i) core::frame::Global().Dispatch();
    assert(native_creates == 3 && native_destroys == 2 && !native_diagonal);
    assert(C::Status().stage == static_cast<unsigned>(world::SceneResources::Stage::Ready));
    assert(C::Release(&owner));
    for (unsigned i = 0; i < 4; ++i) core::frame::Global().Dispatch();
    assert(native_destroys == 3);
    native_creates = native_destroys = 1;
    // 終了時も読み込みが残る場合、Backend だけでなく Session 全体を残す。
    native_load = 0;
    assert(C::Acquire(&owner) && C::Desired(&owner, true, positions, {}));
    for (unsigned i = 0; i < 3; ++i) core::frame::Global().Dispatch();
    assert(native_creates == 2 && native_destroys == 1);
    C::Feature().Shutdown();
    assert(C::Status().retained_on_shutdown && native_destroys == 1);
    assert(pending_native->Load(0) == 0); // Session 内の Native とパスは生存。
    H::Feature().Shutdown();
    core::frame::Global().Reset();
}
}
int main() {
    Resources(); Tint(); MatrixCache(); DrawInstances(); Hook(); ReadMemory(); Ownership();
    CursorBuild(); CursorLifetime(); Ground(); FgobjTint();
    std::cout << "P4a-2: OK\n";
}
