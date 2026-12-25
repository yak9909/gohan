#pragma once
#ifdef GOHAN_DEV

// 地面と建物のメッシュを、並べ替えて描くためにゲームが積む一覧。
// 2 組あり、どちらも 64 個分の場所しか無い。積む関数は数を確かめず、あふれると隣の一覧とヒープの管理の値を書き潰す。
// 潰された物は描かれず、どれが消えるかは積む順で変わる（実機で確認）。描く範囲を広げる時は、先に広い場所へ移す。
namespace gohan::game::field_lists {
bool Wire();
void Enlarge(); // 毎フレーム、ゲームのスレッドから。まだ移していなければ移す
void Restore(); // ゲームを止めて呼ぶ
} // namespace gohan::game::field_lists
#endif
