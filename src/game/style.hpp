#pragma once
#include "game/style_tables.hpp"

// スタイル変更の画面（ハッピーホームデザイナーのキャラクリ）で、画面とゲームの処理が共に使う番号。
namespace gohan::game::style {
inline constexpr int HairStyles = 32, HairPages = HairStyles / int(tables::HairCells);
inline constexpr float PageWidth = 276.0f; // 髪の隣のページとの間（画素）

// 髪の番号。画面は 0〜15 男の子・16〜31 女の子、ゲームは 0〜15・17〜32（16 と 33 は寝癖で、画面には無い）。
constexpr int GameHair(int hair) { return hair < 16 ? hair : hair + 1; }
constexpr int ScreenHair(int game) { return game >= 0 && game < 16 ? game : game >= 17 && game < 33 ? game - 1 : -1; }

struct Choice { // -1 = 選んでいない（変えない）
    int eye_shape = -1, eye_color = -1, skin = -1, hair = -1, hair_color = -1;
    bool operator==(const Choice &) const = default;
};
struct Target {
    enum Kind : std::uint8_t { None, EyeShape, EyeColor, Skin, Hair, HairColor, Mode, Decide, PreviousPage, NextPage } kind = None;
    int index = 0;
    bool operator==(const Target &) const = default;
};
} // namespace gohan::game::style
