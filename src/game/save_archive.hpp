#pragma once
#include "core/signal.hpp"
#include <string>

// ゲームのセーブデータの入れ物を、読むだけで開いて SD へ写す。作業のスレッドから。
namespace gohan::game::save_archive {
enum class End { Ok, Open, Strange, NoSpace, Read, Write, Interrupted };
// folder へ全ファイルを書き、読み直して確かめる。folder は新しい空のフォルダ。stop が立ったらやめる。
End CopyAll(const std::string &folder, core::Signal &stop);
std::uint32_t UniqueId(); // Checkpoint のフォルダの名前に使う番号
} // namespace gohan::game::save_archive
