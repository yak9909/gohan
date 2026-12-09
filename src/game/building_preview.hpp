#pragma once
#include <array>
#include <cstdint>

// 公共事業の設置のプレビューのうち、ゲームの事実に触れる部分。
// ゲームの公共事業のプレビューと同じ組み合わせ（LUT・季節のテクスチャ・モデル）を読み、1 体を半透明で描く。
namespace gohan::game::preview {
inline constexpr unsigned Files = 3;              // 0 = LUT、1 = モデル、2 = テクスチャ
inline constexpr unsigned LutFile = 0, ModelFile = 1, TextureFile = 2;
struct Source {
    char model[48]{};
    char paths[Files][96]{};
    std::uint32_t sizes[Files]{};
    bool ok = false; // 3 本とも見つかった
};
// 建物のモデル名（ファイルは読まない）。fobj_・sobj_ でなければ false。役場・駅などは村の今の見た目で決まる。
// ゲームのスレッドで呼ぶ（名前の表と村のセーブを読む）。
bool ModelName(std::uint16_t id, char (&out)[48]);
void Paths(const char *model, Source &out);
// 3 本の大きさを RomFS から引く。作業のスレッドで呼ぶ（ゲームの関数を呼ばない）。
void ResolveSizes(Source &);

// 自前の体の材質を半透明にする。もとから半透明の材質は TEV の最終段でアルファに掛ける（濃淡を残す）。
struct Translucent {
    std::uintptr_t frags[32]{};  // ブレンドの定数色を毎フレーム書く欄
    std::uintptr_t consts[32]{}; // もとから半透明の材質の定数色 5（アルファだけ書く）
    unsigned frag_count = 0, const_count = 0;
};
void MakeTranslucent(const std::uintptr_t *materials, unsigned count, std::uint8_t alpha, Translucent &out);
void SetAlpha(const Translucent &, std::uint8_t alpha);
// (x, y) に建てた時の体の行列（村の曲面と橋の置き方を含む）。
bool Pose(std::uint16_t id, unsigned x, unsigned y, std::array<float, 12> &matrix);
} // namespace gohan::game::preview
