#pragma once
#include "ui/renderer/renderer.hpp"

namespace gohan::ui::renderer::detail {
Rect ScreenBounds(Screen screen);
Rect Intersect(Rect first, Rect second);
int FindGlyph(char16_t code, Font font);
int Advance(char16_t code, Font font);
} // namespace gohan::ui::renderer::detail
