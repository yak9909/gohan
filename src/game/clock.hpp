#pragma once
#include <cstdint>

// ゲームの日時と、時刻の設定の窓。ゲームのスレッドから呼ぶ（Wire は起動時）。
namespace gohan::game::clock {
// ゲームの日時と同じ並び（曜日は 0 が日曜）。
struct Date {
    std::int32_t year = 0;
    std::uint8_t month = 0, day = 0, weekday = 0, hour = 0, minute = 0, second = 0;
    std::uint16_t millis = 0;
};
bool Wire();
void Shutdown();
bool Read(Date &out);
// 時計に入れてセーブへ書く。
bool Write(const Date &date);
// 時計が普通の部屋か（特別な時計の部屋では変えない）。
bool NormalClockRoom();
// 通信していないか（相手がいない、または自分だけ）。
bool Offline();
std::uint32_t Room();
// 時刻の設定の窓を開く要求（下画面の地図が隠れてから 1 回だけ）。受理されなければ false。
bool RequestTimeMenu();
// ゲームのメニューが空で待機している（時刻の窓が閉じ終わった）。
bool MenuIdle();
} // namespace gohan::game::clock
