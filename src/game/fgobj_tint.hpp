#pragma once
#include <cstdint>

// 村の物体を 1 体ずつ色付けして描く（マップエディターの上画面）。
// 物体の材質は同じモデルの物体で共有されているので書き換えない。村の物体の描画関数の表（2 つ）を包み、
// 色を付けるマスの物体を描く時だけ、材質を結んだ直後に TEV の段 5 へ「定数色と前段を定数のアルファで混ぜる」を足し、
// 描いた後に材質・形状の控えを捨てる（同じモデルのほかの物体に漏れない）。全部ゲームのスレッドで触る。
namespace gohan::game::fgobj_tint {
inline constexpr int TilesX = 112, TilesY = 96;
struct Style { std::uint32_t rgb = 0; std::uint8_t strength = 0; }; // rgb は 0x00BBGGRR

// 表の差し替えの規則（PC でも試す）。表の 2 つが元の関数（調整 0）の時だけ包みに替える。戻す時は自分の値の時だけ戻す。
struct Entry { std::uintptr_t fn; std::int32_t adjust; };
inline bool InstallTable(Entry (&table)[2], std::uintptr_t original0, std::uintptr_t original1, std::uintptr_t wrap0, std::uintptr_t wrap1) {
    if (table[0].fn == wrap0 && table[1].fn == wrap1) return true;
    if (table[0].fn != original0 || table[0].adjust || table[1].fn != original1 || table[1].adjust) return false;
    table[0].fn = wrap0; table[1].fn = wrap1;
    return true;
}
inline void RemoveTable(Entry (&table)[2], std::uintptr_t original0, std::uintptr_t original1, std::uintptr_t wrap0, std::uintptr_t wrap1) {
    if (table[0].fn == wrap0) table[0].fn = original0;
    if (table[1].fn == wrap1) table[1].fn = original1;
}

// kinds: マスごとの種類（0 = 色を付けない、1〜3 = styles の番号 + 1）。112 × 96。null なら何も付けない。
// 包みを入れられなければ false（ほかの改造が表を書き換えている）。
bool Set(const std::uint8_t *kinds, const Style (&styles)[3]);
void Clear(); // 表を戻す（自分の値の時だけ）
} // namespace gohan::game::fgobj_tint
