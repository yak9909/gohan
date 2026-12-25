#pragma once
#ifdef GOHAN_DEV

// 村の屋外にいるまま、地面と建物を、丸い形と平らな形の間で置き直す。ファイルは読み直さない。
// 頂点の元の値はメモリに残っているので、それを書き替えて、描くのに使う VRAM の写しへ送り直す。全部ゲームのスレッドから呼ぶ。
namespace gohan::game::field_flat_live {
bool Wire();
bool Can();            // 今すぐ始められる（村の屋外で、読み込みが終わっている）
void Start(bool flat); // 位置の計算を切り替えた直後に呼ぶ。建物と橋はここで、地面は Step で少しずつ替える
void Step();
bool Busy();
void Shutdown();
} // namespace gohan::game::field_flat_live
#endif
