#pragma once
#include <cstdint>
namespace gohan::features::island_sessions::player_search {
// 一覧を完全に退場し貸出と通信を返した後、ゲームのスレッドから呼ぶ。
bool Start();
void Step();
void Cancel();
bool Busy();
std::uint32_t ExpectedSession(); // 対象の純正受信情報だけを観測する。
void StopForExit(); // 終了の合図だけ。別スレッドから呼べる。
void Shutdown(); // 新規要求は止め、純正通信の解放は親の既存終了処理に任せる。
}
