#include "ui/renderer/internal.hpp"
#include <algorithm>
#include <cstdint>

namespace gohan::ui::renderer {
namespace detail {
Rect ScreenBounds(Screen screen) { return {0, 0, screen == Screen::Bottom ? 320 : 400, 240}; }

Rect Intersect(Rect a, Rect b) {
    if (a.width <= 0 || a.height <= 0 || b.width <= 0 || b.height <= 0)
        return {};
    const std::int64_t left = std::max(a.x, b.x);
    const std::int64_t top = std::max(a.y, b.y);
    const auto right = std::min(std::int64_t(a.x) + a.width, std::int64_t(b.x) + b.width);
    const auto bottom = std::min(std::int64_t(a.y) + a.height, std::int64_t(b.y) + b.height);
    if (right <= left || bottom <= top)
        return {};
    return {static_cast<int>(left), static_cast<int>(top),
            static_cast<int>(right - left), static_cast<int>(bottom - top)};
}
} // namespace detail

game::lyt::ScreenView Canvas::View() const {
    // Begin の前は空の器（指示 0）を見せる。
    static const game::lyt::ScreenHeader empty{};
    if (!header_) return {empty, nullptr, 0};
    return {*header_, commands_, capacity_};
}

void Canvas::Begin(Screen screen, game::lyt::ScreenHeader &header, game::lyt::Command *commands,
                   std::size_t capacity) {
    header_ = &header;
    commands_ = commands;
    capacity_ = capacity;
    screen_ = screen;
    auto &current = header;
    current.count = current.rectangles = current.texts = current.characters = current.estimatedBytes = 0;
    current.pictureLimit = screen == Screen::Bottom ? core::limits::RendererBottomRects
                                                   : core::limits::RendererRects;
    clip_ = detail::ScreenBounds(screen);
    clipped_ = false;
}

bool Canvas::BeginClip(Rect bounds) {
    if (clipped_ || !header_)
        return false;
    clip_ = detail::Intersect(bounds, detail::ScreenBounds(screen_));
    clipped_ = true;
    return true;
}

void Canvas::EndClip() {
    clip_ = detail::ScreenBounds(screen_);
    clipped_ = false;
}
} // namespace gohan::ui::renderer
