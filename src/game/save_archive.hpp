#pragma once
#include "core/signal.hpp"
#include <cstdint>
#include <string>

// ゲームのセーブデータの入れ物を、読むだけで開いて SD へ写す。作業のスレッドから。
// ほかの SD の作業を待たせず、終了の時にすぐやめられるように、少しずつ進める。
namespace gohan::game::save_archive {
enum class End { Busy, Ok, Open, Strange, NoSpace, Read, Write, Interrupted };
// folder は新しい空のフォルダ。Busy を返したら、Step を Busy でなくなるまで呼ぶ。Busy 以外を返した時は、全部閉じてある。
End Begin(const std::string &folder);
End Step(core::Signal &stop); // 全ファイルを書き、読み直して確かめる。stop が立ったらやめる
void Close();                 // 途中の物を閉じる。Begin・Step と同時に呼ばない
std::uint32_t UniqueId();     // Checkpoint のフォルダの名前に使う番号
} // namespace gohan::game::save_archive
