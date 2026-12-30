#pragma once
#include "game/feet_item.hpp"
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace gohan::features::feet_name {
// 足元は毎フレーム読み、名称は値が変わった時と表の読み込み中だけ引き直す。
class Tracker {
  public:
    template<class Publish> void Clear(Publish publish) {
        if (shown_) publish(false, std::uint16_t{}, std::uint16_t{}, std::string_view{});
        shown_ = false;
    }

    template<class Name, class Publish>
    void Step(bool available, std::uint32_t value, bool settled, Name name, Publish publish) {
        if (!available || !game::feet_item::HasItem(value)) {
            Clear(publish);
            return;
        }
        if (shown_ && value == value_ && settled == settled_) {
            if (settled || ++frames_ < RetryFrames) return;
        }
        value_ = value;
        settled_ = settled;
        shown_ = true;
        frames_ = 0;
        const auto id = game::feet_item::Id(value);
        char text[128]{};
        // 番号は名称表の有無とは独立して出す。読み込み中は番号だけ、確定後の不明は白で示す。
        if (!name(id, text, sizeof(text)) || !text[0])
            std::snprintf(text, sizeof(text), "%s", settled ? "不明" : "");
        publish(true, id, game::feet_item::Flags(value), std::string_view{text});
    }

  private:
    static constexpr unsigned RetryFrames = 15;
    std::uint32_t value_ = 0;
    unsigned frames_ = 0;
    bool shown_ = false, settled_ = false;
};
}
