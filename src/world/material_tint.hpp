#pragma once
#include "game/material_tint.hpp"
namespace gohan::world {
class MaterialTint {
  public:
    bool Push(game::material::View view, game::material::Colour colour, std::uint8_t alpha = 0xFF, bool refresh_fragment = false) {
        return patch_.Push(view, colour, alpha, refresh_fragment);
    }
    bool PushMark(game::material::View view, std::uint32_t rgb, std::uint8_t alpha) { return patch_.PushMark(view, rgb, alpha); }
    void Restore() { patch_.Restore(); }
    bool Active() const { return patch_.Active(); }
  private:
    game::material::Patch patch_;
};
} // namespace gohan::world
