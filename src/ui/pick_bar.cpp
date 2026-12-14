#include "ui/pick_bar.hpp"
#include "ui_values.hpp"
#include <cmath>

namespace gohan::ui::pick_bar {
namespace {
namespace ca = core::design::ca2;
float shown = -1.0f;
int at_x = 0, at_y = 0;
}
void Show(float progress, int px, int py) { shown = progress; at_x = px; at_y = py; }
bool Visible() { return shown >= 0; }
void Draw(renderer::Canvas &canvas) {
    if (shown < 0) return;
    constexpr int W = 44, H = 8;
    int x = at_x - W / 2, y = at_y + 12;
    if (y + H > 240) y = at_y - 12 - H;
    if (x < 0) x = 0;
    if (x + W > 320) x = 320 - W;
    const std::uint32_t colour = shown < 0.4f ? ca::Color::Hold::Early : ca::Color::Hold::Late;
    canvas.FillRect({x, y, W, H}, ca::Color::Bar::Fill);
    canvas.FrameRect({x, y, W, H}, colour);
    canvas.FillRect({x + 3, y + 3, W - 6, 2}, ca::Color::Hold::Track);
    canvas.FillRect({x + 3, y + 3, int(std::floor(float(W - 6) * shown + 0.5f)), 2}, colour);
}
} // namespace gohan::ui::pick_bar
