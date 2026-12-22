// キーを離した後の後片付け（game/keyboard_keys）。
#include "game/keyboard_keys.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace gohan::game::keyboard_keys;
struct Button {
    alignas(4) std::uint8_t bytes[300]{};
    Button(std::uint32_t state, bool toggle = false) {
        std::memcpy(bytes + Key::State, &state, 4);
        bytes[Key::Held] = 1;
        bytes[Key::Toggle] = toggle;
    }
    std::uint32_t State() const { std::uint32_t s; std::memcpy(&s, bytes + Key::State, 4); return s; }
    bool Held() const { return bytes[Key::Held]; }
};
int main() {
    const auto yes = [](std::uint8_t *) { return true; };
    const auto no = [](std::uint8_t *) { return false; };
    { Button b(2); Finish(b.bytes, false, yes); assert(b.State() == 0 && !b.Held()); }
    { Button b(2); Finish(b.bytes, false, no); assert(b.State() == 2 && b.Held()); }       // アニメの途中
    { Button b(2, true); Finish(b.bytes, false, yes); assert(b.State() == 2 && b.Held()); } // 押したまま残るキー
    { Button b(1); Finish(b.bytes, false, yes); assert(b.State() == 1 && b.Held()); }      // 押している
    { Button b(0); Finish(b.bytes, true, yes); assert(b.State() == 0 && !b.Held()); }
    { Button b(3); Finish(b.bytes, true, yes); assert(b.State() == 3 && b.Held()); }
    std::puts("keyboard keys: OK");
}
