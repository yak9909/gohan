#pragma once

// 粒の演出が多すぎる時に、描画の命令が置き場をはみ出して、隣のメモリを壊すのを防ぐ。
// ゲームは書く前に残りを確かめない。残りが足りない組は、描かずに待たせる（止まっている間は、粒の動きも進まない）。
namespace gohan::game::particle_guard {
bool Wire();
void Shutdown();
} // namespace gohan::game::particle_guard
