#pragma once

// 自分のプレイヤーの目の形を、セーブに書いた値でその場で読み直す。ゲームは体を作る時にしか読まないため。ゲームのスレッドから。
namespace gohan::game::player_face {
void Reload(); // 頼む。空きの枠が無いなどで始められなければ、次に体が作り直される時に変わる
bool Busy();
void Step(); // 毎フレーム。借りた枠を返し終えるまで続く
} // namespace gohan::game::player_face
