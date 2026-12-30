// 日替わりの処理を 1 つずつ止める書き換えと、しずえスキップを待たせる口。
#include "game/day_change_switches.hpp"
#include "game/shizue_skip.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <set>

using namespace gohan::game;
namespace {
std::map<std::uintptr_t, std::uint32_t> memory;
std::uintptr_t refuse = 0;
unsigned writes = 0;
bool Read(std::uintptr_t at, std::uint32_t &word) { word = memory[at]; return !(at & 3); }
bool Write(std::uintptr_t at, std::uint32_t word) { if (at == refuse) return false; memory[at] = word; ++writes; return true; }
void Sync(std::uintptr_t, std::size_t bytes) { assert(bytes == 4); }
const PatchMemory access{Read, Write, Sync};
std::uint16_t Half(std::uint32_t at) { return std::uint16_t(memory[at & ~3u] >> (at & 2) * 8); }
void Put(std::uint32_t at, std::uint16_t v) { auto &w = memory[at & ~3u]; const auto s = (at & 2) * 8; w = (w & ~(0xFFFFu << s)) | std::uint32_t(v) << s; }

void Table() { // 表そのもの: 重なりが無く、組と選択肢が表を隙間なく覆う
    using namespace day_change;
    std::set<std::uint32_t> halves;
    unsigned site = 0, option = 0;
    for (const auto &s : Sites) {
        const bool arm = s.how == How::SkipArm || s.how == How::ZeroArm || s.how == How::ReturnArm;
        assert(!(s.address & (arm ? 3 : 1)));
        for (unsigned k = 0; k < ((s.how == How::SkipRegister || s.how == How::KeepItems) ? 2u : 4u); k += 2) assert(halves.insert(s.address + k).second);
    }
    for (const auto &g : Groups) { assert(g.first == option && g.count && g.count <= 31); option += g.count; }
    for (const auto &o : Options) { assert(o.first == site && o.count); site += o.count; }
    assert(option == std::size(Options) && site == std::size(Sites));
}
// 照合の値から元の命令は分からないので、違う中身では何も書かずに断る事を見る。
void RefusesOtherCode() {
    memory.clear(); writes = 0;
    day_change::Switches s(access);
    assert(s.Wire() == Result::Unsupported && s.Set(0, 0) == Result::Unsupported);
    s.Shutdown();
    assert(!writes);
}

// しずえスキップの口
unsigned room = 0x63, exits = 0;
shizue_skip::Gate answer = shizue_skip::Gate::Wait;
void Gated() {
    using namespace shizue_skip;
    Sequence q({[] { return room; }, [](Exit &e) { e.slot = 0; return true; }, [] { return true; }, [] {}, [](const Exit &) { ++exits; }, [] { return answer; }});
    for (int i = 0; i < 100; ++i) assert(!q.Step(true)); // 待たせている間は出ない
    answer = Gate::Open;
    assert(q.Step(true) && exits == 1 && !q.Step(true));
    room = 0; q.Step(true); room = 0x63;
    answer = Gate::Shut; // この画面の間は出ない。答えが変わっても同じ
    for (int i = 0; i < 40; ++i) assert(!q.Step(true));
    answer = Gate::Open;
    for (int i = 0; i < 40; ++i) assert(!q.Step(true));
    room = 0; q.Step(true); room = 0x63; // 入り直すとまた効く
    for (int i = 0; i < 29; ++i) assert(!q.Step(true));
    assert(q.Step(true) && exits == 2);
}
} // namespace
void WithRealCode(const char *path);
int main(int argc, char **argv) {
    Table(); RefusesOtherCode(); Gated();
    if (argc > 1) WithRealCode(argv[1]); // ゲームの code.bin を渡した時だけ（手元の確認）
    std::puts("day change OK");
}
void WithRealCode(const char *path) {
    using namespace day_change;
    memory.clear();
    std::FILE *f = std::fopen(path, "rb");
    assert(f);
    std::map<std::uintptr_t, std::uint32_t> original;
    for (const auto &s : Sites) for (std::uint32_t at = s.address & ~3u; at < s.address + 4; at += 4) {
        std::uint32_t w = 0;
        std::fseek(f, long(at - 0x100000), SEEK_SET);
        assert(std::fread(&w, 4, 1, f) == 1);
        original[at] = memory[at] = w;
    }
    std::fclose(f);
    Switches s(access);
    assert(s.Wire() == Result::Ok);
    for (unsigned g = 0; g < GroupCount; ++g) for (unsigned i = 0; i < Groups[g].count; ++i) {
        assert(s.Set(g, ~(1u << i)) == Result::Ok); // 1 つだけ止めると、その呼び出しだけが変わる
        auto want = original;
        std::swap(want, memory);
        for (unsigned k = 0; k < Options[Groups[g].first + i].count; ++k) {
            const auto &site = Sites[Options[Groups[g].first + i].first + k];
            const std::uint32_t code = site.how == How::KeepItems ? 0x2000 : site.how == How::Zero ? 0x46C02000 : site.how == How::SkipArm ? 0xE320F000 : site.how == How::ZeroArm ? 0xE3A00000 : site.how == How::ReturnArm ? 0xE12FFF1E : 0x46C046C0;
            Put(site.address, std::uint16_t(code));
            if (site.how != How::SkipRegister && site.how != How::KeepItems) Put(site.address + 2, std::uint16_t(code >> 16));
            assert(Half(site.address) == std::uint16_t(code));
        }
        std::swap(want, memory);
        assert(want == memory && s.Set(g, ~0u) == Result::Ok && memory == original);
    }
    for (unsigned g = 0; g < GroupCount; ++g) assert(s.Set(g, 0) == Result::Ok);
    writes = 0;
    assert(s.Set(0, 0) == Result::Ok && !writes); // 変わらない時は書かない
    refuse = Sites[0].address & ~3u;
    s.Shutdown(); // 戻せない語があれば、次にもう一度戻す
    refuse = 0;
    s.Shutdown();
    assert(memory == original);
    std::puts("real code OK");
}
