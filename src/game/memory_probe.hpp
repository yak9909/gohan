#pragma once
#ifdef GOHAN_DEV
#include <string>

// 開発用: GPU から見えるメモリを、どの方法でどれだけ借りられるかを試す。借りた分はすぐ返す。
namespace gohan::game::memory_probe {
// 区切りごとに、そこまでの記録を save へ渡す（途中で落ちても残るように）。
using Save = void (*)(const std::string &text);
void Run(std::string &log, Save save);          // OS から直に借りる
void RunAllocators(std::string &log, Save save); // libctru の確保の関数。プラグインでは準備されておらず、落ちることがある
} // namespace gohan::game::memory_probe
#endif
