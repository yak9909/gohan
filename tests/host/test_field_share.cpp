// マップエディターの書き替えを、相手へ順に伝える列。
#include "game/field_share_rules.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace gohan::game::field_share;

namespace {
std::vector<Change> sent;
bool is_empty = true;
const Port port{[](const Change &change) { sent.push_back(change); }, [](std::uint8_t, std::uint8_t) { return is_empty; }};
Change Make(unsigned i, bool erase, std::uint8_t wait = 0) { return {i, std::uint8_t(i % 100), 30, erase, wait}; }
} // namespace

int main() {
    static Outbox box(port);
    // 移動は「消す → 置く」。書き替えた順のまま、少しずつ送る。
    for (unsigned i = 0; i < 20; ++i) box.Add(Make(i, i % 2 == 0));
    assert(sent.empty() && box.Waiting() == 20);
    box.Step(); assert(sent.size() == Outbox::PerFrame);
    box.Step(); box.Step(); assert(sent.size() == 20 && !box.Waiting());
    for (unsigned i = 0; i < 20; ++i) assert(sent[i].value == i && sent[i].erase == (i % 2 == 0));
    // あふれても、捨てずに順番のまま送る。
    sent.clear();
    // 村全体を一度に変えても、1 フレームに送る数は変わらず、順番も崩れない
    constexpr unsigned Whole = 112 * 96 * 2;
    for (unsigned i = 0; i < Whole; ++i) box.Add(Make(i, true));
    assert(sent.empty() && box.Waiting() == Whole);
    for (unsigned i = 0; i < Whole / Outbox::PerFrame; ++i) { box.Step(); assert(sent.size() == (i + 1) * Outbox::PerFrame); }
    for (unsigned i = 0; i < Whole; ++i) assert(sent[i].value == i);
    assert(!box.Waiting());
    box.Clear(); sent.clear(); box.Step(); assert(sent.empty());
    // 飛んでいる途中の物は、着き終わる頃に伝える。その間に置き直していれば伝えない。
    box.Add(Make(7, true, 3)); box.Step(); box.Step(); assert(sent.empty());
    box.Step(); assert(sent.size() == 1 && sent[0].value == 7); box.Step(); assert(sent.size() == 1);
    is_empty = false; sent.clear(); box.Add(Make(8, true, 1)); box.Step(); assert(sent.empty());
    std::puts("field share: ok");
}
