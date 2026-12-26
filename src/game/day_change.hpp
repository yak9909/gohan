#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

// 日替わりの処理。1 つずつ止める事と、しずえスキップの時にも、ゲームの準備をいつもどおり行う事。ゲームのスレッドから。
namespace gohan::game::day_change {
Result Wire();
void Shutdown();
Result Keep(unsigned group, std::uint32_t mask); // group は GroupId。mask は行う処理の印

// しずえスキップでも準備を行うか。ON の間、しずえスキップは準備が終わるまで待つ。
Result SetWithSkip(bool on);
bool WithSkip();
enum class Event { None, Started, Finished, Failed };
Event Step();   // 毎フレーム
bool Preparing(); // 準備を頼んでから終わるまで
} // namespace gohan::game::day_change
