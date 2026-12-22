#pragma once
#include "core/mailbox.hpp"
#include "game/lyt/drawing.hpp"
#include <algorithm>

namespace gohan::ui::renderer::detail {
// 確定前の指示を保持する。帯の再生用に書き換えた drawing とは比べない。
// 比較とコピーを同じロック内で行い、別の作成者や競合後の再送も取りこぼさない。
// 器の容量は画面ごと（Capacity）。容量を越える指示は受け取らない（false）。
template <std::size_t Capacity> class DrawingMailbox {
  public:
    using Value = game::lyt::BasicScreenDrawing<Capacity>;
    bool TryPublish(game::lyt::ScreenView value) {
        if (value.header.count > Capacity || value.header.count > value.capacity) return false;
        if (!mutex_.TryLock()) return false;
        if (!generation_ || !Equal(value_, value)) {
            Copy(value_, value);
            if (++generation_ == 0) ++generation_;
        }
        mutex_.Unlock();
        return true;
    }
    core::MailRead ReadIfNew(Value &value, std::uint32_t &generation) {
        if (!mutex_.TryLock()) return core::MailRead::Busy;
        if (!generation_ || generation_ == generation) {
            mutex_.Unlock();
            return core::MailRead::Unchanged;
        }
        Copy(value, value_);
        generation = generation_;
        mutex_.Unlock();
        return core::MailRead::Updated;
    }

  private:
    static bool Equal(const game::lyt::Box &a, const game::lyt::Box &b) {
        return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
    }
    static bool Equal(const Value &a, game::lyt::ScreenView view) {
        const auto &b = view.header;
        if (a.count != b.count || a.rectangles != b.rectangles || a.texts != b.texts ||
            a.characters != b.characters || a.estimatedBytes != b.estimatedBytes || a.pictureLimit != b.pictureLimit)
            return false;
        for (std::size_t i = 0; i < a.count; ++i) {
            const auto &x = a.commands[i], &y = view.commands[i];
            if (x.kind != y.kind || !Equal(x.bounds, y.bounds) || !Equal(x.clip, y.clip) || x.color != y.color)
                return false;
            if (x.kind == game::lyt::Kind::Text) {
                if (x.font != y.font || x.scale != y.scale || x.slot != y.slot || x.length != y.length) return false;
                const char16_t *s = a.Text(x), *t = b.Text(y);
                if (!s || !t || !std::equal(s, s + x.length, t)) return false;
            } else if (x.kind == game::lyt::Kind::Image || x.kind == game::lyt::Kind::Repeat ||
                       x.kind == game::lyt::Kind::Key) {
                if (x.scale != y.scale || x.slot != y.slot || x.texture != y.texture || !Equal(x.source, y.source))
                    return false;
            }
        }
        return true;
    }
    // 見出しと文字の表は丸ごと、命令は数の分だけ写す。
    static void Copy(Value &to, game::lyt::ScreenView from) {
        static_cast<game::lyt::ScreenHeader &>(to) = from.header;
        std::copy_n(from.commands, from.header.count, to.commands);
    }
    static void Copy(Value &to, const Value &from) { Copy(to, game::lyt::ScreenView(from)); }
    core::SpinMutex mutex_;
    Value value_{};
    std::uint32_t generation_ = 0;
};
} // namespace gohan::ui::renderer::detail
