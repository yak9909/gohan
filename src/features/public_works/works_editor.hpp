#pragma once
#include "menu/binding.hpp"

// 公共事業エディター（村 > 公共事業エディター。group = editor の画面）。
// カメラだけを動かして離れた所の建物を置く・動かす・消す。スライドパッドでカーソル、L/R でモード（配置→移動→削除）、
// 十字・タッチで下画面の一覧（建物）、A で実行、X でカーソルの建物の種類をコピー、B または再実行で閉じる。
namespace gohan::features::public_works::editor {
bool Wire();
void Shutdown();
menu::Result Open();
bool Step();
void Close();
} // namespace gohan::features::public_works::editor
