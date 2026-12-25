#pragma once
#include "game/choice_window.hpp"
#include "game/generated/api.hpp"
#include "game/patch_set.hpp"

// 持ち物の画面の手紙のボタンを、ハッピーホームデザイナーのゴミ箱に置き換える。
// 掴んだ品を落とすと捨て、ゴミ箱を押すと「捨てるものをえらぶ／全て削除／やめる」を出す。
// 「捨てるものをえらぶ」は、ゲームの複数選択の画面（どれを捨てる？）を開く。
// 左右の矢印で、手紙のボタンとゴミ箱を切り替える。
namespace gohan::game::pocket_trash {
// 起動時（ゲームを止めた間）に呼ぶ。フックはここでかけ、項目の値はフックの中で見る。
Result Wire();
void Enable(bool on); // ゲームのスレッドから
struct Input {
    bool menu_visible = false;
    ChoiceWindow::Keys keys;
    bool touching = false;
    int x = 0, y = 0; // 下画面の画素
};
struct Output {
    bool choosing = false;    // 確認を出している間（ゲームの入力とタッチを全部止める）
    bool capture = false;     // 矢印を押している（指を離すまで、ゲームへタッチを渡さない）
    bool refused = false;     // 選ぶ画面を開けなかった
    bool build_failed = false; // 組めなかった（続けて失敗している間は最初の 1 回だけ）
};
// 毎フレーム、ゲームのスレッドから。
Output Step(const Input &);
// 品を引いて地面へ落とした時に、ゲームより先に呼ぶ。引き受けたら true（ゲームには渡さない）。ゴミ箱が OFF でも効く。
using GroundDrop = bool (*)(generated::BsMenuItem *screen, unsigned slot);
void SetGroundDrop(GroundDrop handler);
void Shutdown();
} // namespace gohan::game::pocket_trash
