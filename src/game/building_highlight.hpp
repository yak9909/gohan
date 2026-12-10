#pragma once
#include <cstdint>

// 選んだ建物に色を合成し、不透明度を sin 波で揺らす。
//
// 建物の部品はゲームのデータだけで集める: 建物の管理役の一覧の実体 → 子プロセス（基本の管理役のノード
// +8・+16）→ 各オブジェクトのヒープの見出しの大きさの範囲にある nw::gfx::Model・SkeletalModel の参照
// （範囲から参照される hobj:: の中・役場の旗も）。役場は横のふるさとチケットマシンも集める。
// 材質ごとに TEV の最終段を「前段と定数色を混ぜる」に替え、フラグメント設定を定数アルファのブレンドにする。
// 簡易の書き出し関数はそのモデルだけ汎用の物へ差し替える。写しと元の値は gohan の領域に持ち、
// 光らせている間だけ確保する。全部ゲームのスレッドで触る。
namespace gohan::game::highlight {
struct Params {
    std::uint32_t colour = 0x00FFB060u; // 0x00BBGGRR
    std::uint8_t tint = 0xB0;           // 色の合成度合い
    std::uint8_t alpha = 0xD0;          // 不透明度の中心（255 = 不透明）
    std::uint8_t wave = 0x40;           // 不透明度の揺れ幅
    std::uint8_t speed = 11;            // 揺れの速さ 1〜100（100 で 10 フレーム周期）
};
inline constexpr std::uint32_t Blue = 0x00FFB060u, Red = 0x004040FFu, White = 0x00FFFFFFu;
enum class State : std::uint8_t { Off, Pending, Active, Failed };

// 建物表の (id, x, y) の建物を光らせる（次のフレームから。建てた直後は実体ができるまで 3 秒やり直す）。
void Select(std::uint16_t id, std::uint8_t x, std::uint8_t y);
void Clear();    // 次のフレームで戻す
void ClearNow(); // 今すぐ戻す（建物を消す・動かす前）。ゲームのスレッドから
void SetParams(const Params &);
const Params &GetParams();
// 色と合成度合いだけ替える（tint が負ならメニューの値）。次のフレームから反映。
void SetStyle(std::uint32_t colour, int tint);
bool Current(std::uint16_t &id, std::uint8_t &x, std::uint8_t &y);
State GetState();
unsigned MaterialCount();
// 毎フレーム（ゲームのスレッド）。光らせている間と要求がある間だけ呼ばれればよい。
void Step();
bool Busy(); // 要求・やり直し・光らせている間は真
} // namespace gohan::game::highlight
