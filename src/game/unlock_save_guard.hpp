#pragma once
namespace gohan::game::unlock_save_guard {
// 確認と確定の共通条件。各操作はこれに加え、保存先の本人と範囲を個別に照合する。
bool Wire();
void Shutdown();
bool Allowed();
} // namespace gohan::game::unlock_save_guard