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
        if (shown_) publish(std::string_view{});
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
        const bool buried = game::feet_item::Buried(value);
        const char *prefix = buried ? "埋: " : "";
        const int offset = std::snprintf(text, sizeof(text), "%s", prefix);
        const auto room = sizeof(text) - static_cast<std::size_t>(offset);
        auto *out = text + offset;
        if (!name(id, out, room) || !out[0])
            std::snprintf(out, room, settled ? "不明 %04X" : "%04X", unsigned(id));
        publish(std::string_view{text});
    }

  private:
    static constexpr unsigned RetryFrames = 15;
    std::uint32_t value_ = 0;
    unsigned frames_ = 0;
    bool shown_ = false, settled_ = false;
};
}
