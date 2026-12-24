// 自分のアニメの記録と、番号ごとの速さ。
#include "game/player_anim_rules.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace gohan::game::player_anim;
namespace {
void TestHistory() {
    History h;
    for (const std::uint16_t id : {0x5D, 0x5E, 0x5F, 0x5D}) h.Add(id);
    assert((h.All() == std::vector<std::uint16_t>{0x5D, 0x5F, 0x5E})); // 新しい順。同じ番号は 1 つ
    h.Add(Count);
    assert(h.All().size() == 3); // 「無し」は残さない
    for (std::uint16_t id = 0; id < 200; ++id) h.Add(id);
    assert(h.All().size() == History::Max && h.All().front() == 199);
}
void TestRules() {
    Rules r;
    assert(r.Set({0x5D, 4}) && r.Set({0x5D, 2}) && r.Size() == 1 && r.Find(0x5D)->rate == 2);
    assert(!r.Set({0x5D, 0}) && !r.Set({0x5D, -1}) && !r.Set({0x5D, std::nanf("")}) && !r.Set({Count, 2}));
    assert(r.Find(0x5D)->rate == 2 && !r.Find(0x5E));
    assert(r.Remove(0x5D) && !r.Remove(0x5D));
    for (unsigned i = 0; i < Rules::Max; ++i) assert(r.Set({std::uint16_t(i), 2}));
    assert(!r.Set({100, 2}) && r.Set({0, 3}));
}
// ゲームの進め方をまねる: くり返しは 1 周分を引き、「前 < 目印 ≤ 今」（折り返しなら、どちらか）で目印 0 を見る。
unsigned UpdatesPerLoop(float length, float rate) {
    float now = 0;
    for (unsigned n = 1; n < 100; ++n) {
        const float before = now;
        now = std::fmod(now + rate, length);
        if (now < before || now == 0) return n;
    }
    return 100;
}
void TestQuickTools() {
    const auto rule = [](std::uint16_t id) { for (const auto &r : QuickTools) if (r.id == id) return r; assert(false); return Rule{}; };
    assert(UpdatesPerLoop(12, 1) == 12 && UpdatesPerLoop(12, 13) >= 11); // 1 周を少し超えると、元と同じくらい遅い
    assert(UpdatesPerLoop(12, rule(0x5E).rate) <= 2 && UpdatesPerLoop(16, rule(0x48).rate) <= 2);
    assert(rule(0x5D).rate >= 4 && rule(0x47).rate >= 6);             // 1 回で終わりのコマに着く
    assert(rule(0x5F).start == 9 && rule(0x49).rate >= 10);           // 当たりのコマに、最初の判定で着く
}
} // namespace
int main() {
    TestHistory();
    TestRules();
    TestQuickTools();
    std::puts("player_anim OK");
}
