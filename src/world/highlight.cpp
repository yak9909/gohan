#include "world/highlight.hpp"
#include "core/frame.hpp"
#include "game/town_buildings.hpp"
#include "world/frame_order.hpp"

namespace gohan::world::Highlight {
namespace {
namespace hl = game::highlight;
bool on_frame = false;
void Step() {
    hl::Step();
    if (hl::Busy()) return;
    core::frame::Global().Remove(Step);
    on_frame = false;
}
void Ensure() {
    // 建物を消す・動かす前に、光らせている材質を戻してもらう（実体と一緒に消えるため）。
    game::town::SetBeforeVisualChange(hl::ClearNow);
    if (on_frame) return;
    const auto r = core::frame::Global().Add(Step, order::Highlight).result;
    on_frame = r == core::frame::Result::Queued || r == core::frame::Result::Unchanged;
}
} // namespace
void Select(std::uint16_t id, std::uint8_t x, std::uint8_t y) { hl::Select(id, x, y); Ensure(); }
void Clear() { hl::Clear(); if (on_frame) return; hl::ClearNow(); }
void SetStyle(std::uint32_t colour, int tint) { hl::SetStyle(colour, tint); }
bool Active() { return hl::GetState() == hl::State::Active; }
unsigned MaterialCount() { return hl::MaterialCount(); }
} // namespace gohan::world::Highlight
