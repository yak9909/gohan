#pragma once
#include "game/island_identity.hpp"
#include "ui/renderer/renderer.hpp"

namespace gohan::ui::island_overlay {
// ゲームのスレッドから呼び、上画面の共通Canvasに載せる。通信情報をファイルへ保存しない。
void Set(const game::island_identity::Snapshot &value);
// OFF操作は別のスレッドでも表示だけを直ちに取り下げる。実データの更新は次のフレーム。
void Hide();
bool Visible();
std::uint32_t Revision();
bool Paint(renderer::Canvas &canvas);
// 終了通知の別スレッドからも可。以後の表示を止める。
void Stop();
}
