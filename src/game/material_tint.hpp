#pragma once
#include "game/write_log.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace gohan::game::material {
using Tev = std::array<std::uint32_t, 61>;
enum class Plan { Free, Compact, Replace };
struct Colour { std::uint32_t rgb = 0; std::uint8_t strength = 0; };
// View は材質の写しにも、描画コールバック中の一時変更にも使える。
// 書き戻すまで、指す全領域を生かしておくこと。
struct View {
    Tev *tev = nullptr;
    std::uint32_t *palette = nullptr; // Constant0 等を含む55語
    std::uint32_t *tev_key = nullptr;
    std::uint32_t *fb_read = nullptr, *blend = nullptr, *blend_colour = nullptr, *frag_key = nullptr;
    bool lut_valid = false;
};
Plan Prepare(Tev &, std::span<const std::uint32_t, 55> palette);
// 検査済みの材質から TEV を写し、LUT の相対参照を写しの置き場へ合わせる。
bool CopyTev(const View &, Tev &copy);
void ScaleAlpha(Tev &, bool tint);
std::uint32_t Constant(Colour, bool premultiplied);
class Patch {
  public:
    Patch() = default;
    ~Patch() { Restore(); }
    // alpha が 0xFF でなければ、段 4 を「色 = 前段、アルファ = 前段 × Constant4 のアルファ」にして薄く描く
    // （段 4 が素通しで、最終段を積和にしない時だけ。できなければ何も書かずに false）。
    // refresh_fragment は、直前にフラグメントの設定を書き換えて描いた時に、書き出し直させる。
    bool Push(View, Colour, std::uint8_t alpha = 0xFF, bool refresh_fragment = false);
    // 単色の板（印）: 全段を「定数をそのまま」、Constant5 = alpha と色、ブレンド = SRC_A / 1 − SRC_A。
    // フラグメントの設定が体の物でなければ false。
    bool PushMark(View, std::uint32_t rgb, std::uint8_t alpha);
    void Restore();
    bool Active() const { return static_cast<bool>(log_); }
  private:
    std::unique_ptr<WriteLog<12>> log_;
};
bool Resolve(std::uintptr_t material, View &);
} // namespace gohan::game::material
