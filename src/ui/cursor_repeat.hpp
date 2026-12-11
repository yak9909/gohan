#pragma once
#include <cstdint>

namespace gohan::ui {
// エディターのカーソルを押し続けで動かす規則（公共事業エディターで利用者と合わせた値。マップエディターも同じ）。
// 1 回の Step = 1 ティック（エディターの 1 フレーム）。向きごとに別に数える。
//   押した瞬間に 1 マス、押し続けると 12 ティック後から 4 ティックごと（約 200ms 後から約 64ms ごと）。
//   どれかの向きが連続移動に入っている間（離して Grace ティック以内も含む）に別の向きを入れたら、
//   その向きは待たずに連続移動にする。斜めを足しても連続移動がやり直しにならない。
class CursorRepeat {
  public:
    enum : std::uint32_t { Up = 1u, Down = 2u, Left = 4u, Right = 8u };
    void Reset() {
        for (auto &h : hold_) h = 0;
        repeating_ago_ = 0xFFFFu;
    }
    // held: Up/Down/Left/Right の組。戻り値: このティックで 1 マス動かす向きの組。
    std::uint32_t Step(std::uint32_t held) {
        bool repeating = false;
        for (auto h : hold_) repeating = repeating || h > RepeatStart;
        if (repeating) repeating_ago_ = 0;
        else if (repeating_ago_ < 0xFFFFu) ++repeating_ago_;
        const bool fast = repeating_ago_ <= Grace;
        std::uint32_t fire = 0;
        for (unsigned i = 0; i < 4; ++i)
            if (PadRepeat(hold_[i], (held & (1u << i)) != 0, fast)) fire |= 1u << i;
        return fire;
    }
  private:
    static constexpr std::uint32_t RepeatStart = 12, RepeatEvery = 4, Grace = 3;
    static bool Repeat(std::uint32_t &counter, bool held) {
        if (!held) { counter = 0; return false; }
        ++counter;
        return counter == 1 || (counter > RepeatStart && (counter - RepeatStart) % RepeatEvery == 0);
    }
    static bool PadRepeat(std::uint32_t &counter, bool held, bool fast) {
        if (held && counter == 0 && fast) { counter = RepeatStart; return true; }
        return Repeat(counter, held);
    }
    std::uint32_t hold_[4] = {0, 0, 0, 0};
    std::uint32_t repeating_ago_ = 0xFFFFu;
};
} // namespace gohan::ui
