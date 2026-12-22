#pragma once
#include <cstdint>

// キーボードのキーの更新の手直し。ゲームのキーは、離した後の後片付けに 2 フレームかかり、その間に別のキーを押した瞬間を
// 取りこぼす。更新の前に同じ後片付けを済ませ、続けて押せるようにする。ゲームのスレッド。
namespace gohan::game::keyboard_keys {
// キーの部品の欄。held が立った部品が 1 つでもあると、ゲームはほかの部品を更新しない。
struct Key {
    static constexpr unsigned Held = 12, State = 16, Toggle = 281;
};
// repeats は押し続けると繰り返すキー（後退など）。done は離すアニメが済んだか。
template <class Done> void Finish(std::uint8_t *key, bool repeats, Done done) {
    auto &state = *reinterpret_cast<std::uint32_t *>(key + Key::State);
    if (!repeats && state == 2 && !key[Key::Toggle] && done(key)) state = 0;
    if (state == 0) key[Key::Held] = 0;
}
bool Supported();
void SkipReleaseWait(std::uint32_t flags);
} // namespace gohan::game::keyboard_keys
