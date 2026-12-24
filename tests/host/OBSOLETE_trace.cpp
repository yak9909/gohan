#error "古い試験です。使わないでください（理由は下）"
// 古い理由: 記録の部品 src/core/trace.hpp は、製品のどこからも使われていない（2026-12-24 に確認）。
// 代わり: 無し。記録の部品をまた使う時は、新しい試験として書き直す。
#include "core/trace.hpp"
#include <cassert>
using namespace gohan;

static void TestTrace() {
    core::trace::SetFrame(5); core::trace::Mark("a", 1, 2);
#ifdef GOHAN_DEV
    assert(core::trace::Count() == 1 && core::trace::At(0).frame == 5 && core::trace::At(0).b == 2);
    for (int i = 0; i < 100; ++i) core::trace::Mark("x", i);
    assert(core::trace::Count() == core::trace::Capacity && core::trace::At(core::trace::Count() - 1).a == 99);
#else
    assert(core::trace::Count() == 0);
#endif
}
