// 持ち替えの時にモデルを SD から読む、順番と待ち方。
#include "game/item_model_fetch.hpp"
#include <cassert>

using gohan::game::item_model::Fetch;
using Answer = Fetch::Answer;
namespace {
constexpr std::uint16_t A = 0x3359, B = 0x28F6;
void Normal() {
    Fetch f;
    assert(f.Ask(A, 1000) == Answer::Read);
    for (unsigned t = 1016; t < 1100; t += 16) assert(f.Ask(A, t) == Answer::Wait);
    assert(f.Arrive(true, true, 1100));
    assert(f.Ask(A, 1116) == Answer::Have && f.Ask(A, 1132) == Answer::Have); // 続けて使う人にも、読み直さずに渡す
    assert(!f.Expire(1100 + Fetch::KeepMs - 1) && f.Expire(1100 + Fetch::KeepMs) && !f.Expire(9999));
    assert(f.Ask(A, 9999) == Answer::Read); // 捨てた後は読み直す
}
void TakesTurns() {
    Fetch f;
    assert(f.Ask(A, 0) == Answer::Read && f.Ask(B, 0) == Answer::Wait);
    f.Arrive(true, true, 50);
    assert(f.Ask(B, 60) == Answer::Wait); // A を頼んだ人が受け取るまで捨てない
    assert(f.Ask(A, 66) == Answer::Have && f.Ask(B, 66) == Answer::Read);
    f.Arrive(true, true, 100);
    // 頼んだ人が来なくなった中身は、時間が過ぎれば譲る
    assert(f.Ask(A, 110) == Answer::Wait && f.Ask(A, 100 + Fetch::KeepMs) == Answer::Read);
}
void Failures() {
    Fetch f;
    assert(f.Ask(A, 0) == Answer::Read && !f.Arrive(false, true, 20));
    assert(f.Ask(A, 30) == Answer::Failed && f.Ask(A, 40) == Answer::Read); // 次に持ち替えた時は、また試す
    assert(!f.Arrive(true, false, 60) && f.Ask(A, 70) == Answer::Read);     // 組が替わった中身は使わない
    f.Arrive(true, true, 80);
    f.Renew();
    assert(!f.Expire(9999) && f.Ask(A, 90) == Answer::Read);
    f.Renew(); // 読んでいる間は、届いた時に決める
    assert(f.Ask(A, 100) == Answer::Wait);
}
void NeverHangs() {
    Fetch f; // 頼めない
    unsigned t = 0;
    for (; t <= Fetch::GiveUpMs; t += 16) { assert(f.Ask(A, t) == Answer::Read); f.Refused(); }
    assert(f.Ask(A, t) == Answer::Failed && f.Ask(A, t + 16) == Answer::Read);
    Fetch g; // 頼んだまま戻らない
    assert(g.Ask(A, 0) == Answer::Read);
    for (t = 16; t <= Fetch::GiveUpMs; t += 16) assert(g.Ask(A, t) == Answer::Wait);
    assert(g.Ask(A, t) == Answer::Failed);
    assert(g.Arrive(true, true, t + 16) && g.Ask(A, t + 32) == Answer::Have); // 遅れて届いても続けられる
    Fetch h; // 頼めないまま来なくなり、後で別の人が来た
    assert(h.Ask(A, 0) == Answer::Read);
    h.Refused();
    assert(h.Ask(B, 60000) == Answer::Read);
}
} // namespace
int main() { Normal(); TakesTurns(); Failures(); NeverHangs(); }
