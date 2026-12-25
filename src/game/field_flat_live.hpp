#pragma once
#ifdef GOHAN_DEV

// 村の屋外にいるまま、地面と建物を、丸い形と平らな形の間で置き直す。ファイルは読み直さない。
// 頂点の元の値はメモリに残っているので、それを書き替えて、描くのに使う VRAM の写しへ送り直す。全部ゲームのスレッドから呼ぶ。
namespace gohan::game::field_flat_live {
// 終わった時の結果。left: その物の部品として、つじつまが合わず、触らなかった数。
struct Report {
    unsigned acres = 0, failed = 0, parts = 0, shadows = 0, left = 0, capacity = 0, used = 0;
    bool finished = false; // GPU の仕事の列が空かず、途中であきらめたら false
};
bool Wire();
bool Can();            // 今すぐ始められる（村の屋外で、読み込みが終わっている）
void Start(bool flat); // 位置の計算を切り替えた直後に呼ぶ。建物と橋はここで、地面は Step で少しずつ替える
bool Step(Report &out); // 終わったフレームだけ true
bool Busy();
void Shutdown();
} // namespace gohan::game::field_flat_live
#endif
