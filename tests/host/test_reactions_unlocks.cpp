#include "features/reactions_unlocks/flow.hpp"
#include <cassert>

using namespace gohan::features::reactions_unlocks;
void CheckRows(const Flow &flow) {
    const auto rows = flow.Describe();
    assert(rows.count >= 2 && rows.count <= 6 && rows.lines[rows.Cancel()] == u"やめる");
    for (unsigned i = 0; i < rows.count; ++i) assert(!rows.lines[i].empty() && rows.lines[i].size() <= 16);
}
int main() {
    Flow flow;
    for (const auto kind : {Kind::Machine, Kind::Catalog, Kind::Boat}) {
        flow.Begin(kind); CheckRows(flow);
        assert(flow.At() == Stage::Confirm && flow.Decide(1) == Next::Cancel && flow.At() == Stage::Idle);
        flow.Begin(kind); assert(flow.Decide(0) == Next::Apply && flow.At() == Stage::Commit);
        assert(flow.Decide(0) == Next::Cancel); // 二重決定なし
    }
    for (int action = 0; action < 2; ++action) {
        flow.Begin(Kind::Songs); CheckRows(flow);
        assert(flow.Decide(action) == Next::More && flow.Fill() == (action == 0)); CheckRows(flow);
        if (action == 1) assert(flow.Describe().lines[0] == u"91曲の登録を全消去");
        assert(flow.Decide(1) == Next::Cancel);
        flow.Begin(Kind::Songs); flow.Decide(action);
        assert(flow.Decide(0) == Next::Apply && flow.Selected() == Kind::Songs);
    }
    for (int kind = 0; kind < 4; ++kind) {
        for (int action = 0; action < 2; ++action) {
            flow.Begin(Kind::Book); CheckRows(flow);
            assert(flow.Decide(kind) == Next::More && flow.At() == Stage::Operation); CheckRows(flow);
            assert(flow.Decide(action) == Next::More && flow.At() == Stage::Confirm); CheckRows(flow);
            assert(flow.BookCategory() == static_cast<Category>(kind) && flow.Fill() == (action == 0));
            if (action == 1) assert(flow.Describe().lines[0].find(u"サイズ") != std::u16string_view::npos);
            assert(flow.Decide(0) == Next::Apply);
        }
    }
    flow.Begin(Kind::Book); assert(flow.Decide(4) == Next::Cancel);
    flow.Begin(Kind::Book); flow.Decide(2); assert(flow.Decide(2) == Next::Cancel);
    flow.Begin(Kind::Book); flow.Decide(3); flow.Decide(1); assert(flow.Decide(1) == Next::Cancel);
    flow.Begin(Kind::Songs); assert(flow.Decide(-1) == Next::Cancel);
    flow.Begin(Kind::Book); assert(flow.Decide(99) == Next::Cancel);
}