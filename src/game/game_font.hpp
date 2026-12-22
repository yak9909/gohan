#pragma once
#include "game/generated/api.hpp"
#include <cstddef>
#include <cstdint>

namespace gohan::game {
// ゲームが読み込み済みの書体（ResFont）の表を読むだけの窓口。書体を所有せず、解放しない。
// 表（FINF・CMAP・CWDH）は書体の資源（CFNU）の中にある。全ての参照を資源の範囲で検査する。
class GameFontMetrics {
  public:
    // 資源の先頭が CFNU で、FINF が資源の中にある時だけ true。
    bool Bind(const generated::NwFontResFont *font);
    bool Bound() const { return font_ != nullptr; }
    const generated::NwFontResFont *Font() const { return font_; }
    // 字形番号。表に無い字は代わりの字形（fallback が true の時）か -1。BMP 外は -1。
    int Glyph(char32_t code, bool fallback = true) const;
    // ゲームが自前の字形で描く字か（代わりの字形でない）。
    bool Drawable(char32_t code) const;
    // 送り幅（書体の画素）。字形が無ければ 0。
    int RawAdvance(int glyph) const;
    // 送り幅を倍率（lyt::GameFontScaleUnit 分の 1 単位、例 225 は 0.5625 倍）で画面の画素にした値。
    float Advance(char32_t code, unsigned scale) const;
    int LineFeed() const;
    int Height() const;
    int Width() const;

  private:
    const generated::NwFontResFont *font_ = nullptr;
    const generated::NwFontFinf *info_ = nullptr;
    std::uintptr_t begin_ = 0, end_ = 0;
    bool Inside(const void *p, std::size_t bytes) const;
};

// 通常の書体（Garden の UI 用、slot 0）を返す。管理者が無いか読み込みが終わっていなければ nullptr。
// 表を読むだけの関数を呼ぶので、どのスレッドから呼んでもよい。寿命は保証しない（使う直前に Bind し直す）。
const generated::NwFontResFont *LoadedUiFont();
#ifndef __3DS__
void SetLoadedUiFontForHost(const generated::NwFontResFont *font);
#endif

// 文字列を倍率 scale（lyt::GameFontScaleUnit 分の 1 単位）で描いた時の幅（画面の画素、切り上げ）。書体が無ければ 0。
int GameTextWidth(const GameFontMetrics &metrics, const char16_t *text, std::size_t length, unsigned scale);
} // namespace gohan::game
