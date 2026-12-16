#pragma once
#include "game/patch_set.hpp"
#include <cstdint>

// 模様替えの画面の上段に、家具・壁掛け・壁と床のリストを開くタブを足す。品を決めると、家具は近い空きマスへ出て、
// 壁と床は貼り替わる。Wire・Shutdown 以外はゲームのスレッドから。
namespace gohan::game::room_catalog {
enum class Resources { Loading, Ready, Failed };
struct Input {
    std::uint16_t buttons = 0; // 遮断前の値。並びは core::input_block::part と同じ
    bool touching = false;
    int x = 0, y = 0;
    bool others = false; // メニューやデスクトップなど、ほかの画面が入力を使っている
};
enum class Notice { None, Tabs, File, Layout, Memory }; // タブを組めない・arc を読めない・窓を組めない・空きが足りない
struct Output {
    bool block_all = false;   // ゲームの入力を全部止める
    bool block_x = false;     // タブが出ている間。X は押した瞬間からこちらで使う
    bool block_touch = false; // 今の指を、離すまでゲームへ渡さない
    Notice notice = Notice::None;
};
Result Wire(); // 起動時（ゲームを止めた間）。背景を薄くするフック 1 本
void RequestResources(); // タブの arc・品の並び・絵の索引・品の名前。失敗した後に呼ぶと読み直す
Resources ResourceState();
void Enable(bool on);
bool Enabled(); // 項目が ON。長押しの複製（room_copy）もこの間だけ効く
Output Step(const Input &); // 毎フレーム
// リストが開いていて（ゲームの入力は止まっている）、ほかの画面が入力を使っていない。室内カメラはこの間も動かす。
bool CameraFocus();
bool Busy(); // リストが開いている（出入りも含む）か、決めた品を出すのを待っている
void Shutdown(); // ゲームを止めて呼ぶ
} // namespace gohan::game::room_catalog
