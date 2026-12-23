#pragma once
#include "game/item_model.hpp"
#include <string>
#include <vector>

// ゲームのカタログの画面を、分類を選ぶ本を飛ばして一覧から直に開き、並べる物を自前の行に替える。開発版だけ。
// 公共事業の一覧と同じ開き方を使う。画面の出入り・「もどる」「けってい」・上画面の切り替えは全部ゲームが行う。
// 下画面が隠れてから Request を呼ぶ。Wire・Shutdown 以外はゲームのスレッドから。
namespace gohan::game::model_catalog {
inline constexpr std::size_t MaxRows = 512;
Result Wire();
void Shutdown();
// 並べる行と、初めに選んでおく行（-1 = 選ばない）。画面が無い時だけ。
bool SetRows(std::vector<std::string> rows, int selected);
bool Request();   // 開く要求。受理されなければ false
bool Present();   // 画面の一覧がある
bool Live();      // 出入りが済んで、選べる
void Close();     // 閉じる。出入りの途中なら、済んでから閉じる
void Step();      // 毎フレーム
int Selected();   // 今の行。無ければ -1
// 「けってい」を押せるか。行が変わるたびに false へ戻る。
void Allow(bool usable);
// 閉じた後に 1 回だけ true。row は「けってい」で決めた行、「もどる」なら -1。
bool TakeResult(int &row);
void Clear();     // 行を捨てる（画面が無くなった後）
} // namespace gohan::game::model_catalog
