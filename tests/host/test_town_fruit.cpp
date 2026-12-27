#include "game/town_fruit.hpp"
#include <cassert>

using namespace gohan::game;
using namespace gohan::game::town_fruit;

int main() {
    struct Buffer { std::uint16_t before; Field fruit; std::uint16_t after; } buffer{0xCAFE, {First, 0}, 0xBEEF};
    Snapshot saved;
    int current = -1;
    const View local{&buffer.fruit, true};
    assert(ReadChoice(local, saved, current) && current == 0);
    // キャンセルは読み取りだけなので無変更。
    assert(buffer.fruit.id == First && buffer.fruit.flags == 0);
    for (int i = 0; i < Count; ++i) {
        assert(ApplyChoice(local, saved, i) == Result::Ok);
        assert(ReadChoice(local, saved, current) && current == i);
        assert(buffer.fruit.id == First + i && buffer.fruit.flags == 0);
        assert(buffer.before == 0xCAFE && buffer.after == 0xBEEF);
    }
    assert(ApplyChoice(local, saved, -1) == Result::Unsupported);
    assert(ApplyChoice(local, saved, Count) == Result::Unsupported);
    assert(ApplyChoice({&buffer.fruit, false}, saved, 0) == Result::NotReady);
    assert(ApplyChoice({nullptr, true}, saved, 0) == Result::NotReady);
    Field other{First, 0};
    assert(ApplyChoice({&other, true}, saved, 0) == Result::NotReady);
    assert(other.id == First && buffer.fruit.id == First + Count - 1);
    buffer.fruit.id = First;
    assert(ApplyChoice(local, saved, 1) == Result::NotReady); // 開いた後にゲームが値を変更した
    buffer.fruit.flags = 0xCAFE;
    assert(!ReadChoice(local, saved, current));
    assert(ApplyChoice(local, saved, 1) == Result::NotReady);
    assert(buffer.fruit.flags == 0xCAFE && buffer.fruit.id == First);
    buffer.fruit = {First + Count, 0};
    assert(!ReadChoice(local, saved, current));
    assert(ApplyChoice(local, saved, 0) == Result::NotReady);
    assert(buffer.fruit.id == First + Count);
    buffer.fruit = {0xA001, 0};
    assert(!ReadChoice(local, saved, current));
    assert(!ReadChoice({nullptr, false}, saved, current));
}
