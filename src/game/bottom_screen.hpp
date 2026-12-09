#pragma once
#include <cstdint>
namespace gohan::game {
struct BottomScreenSnapshot {
    std::uint32_t room = 0;
    bool available = false, tab_settled = false, commands_consumed = false;
    bool tab_command_consumed = false;
    bool map_present = false, other_present = false, tabs_present = false;
    bool menu_open = false, menu_close_ready = false, chat_close_ready = false;
    bool field_ready = false, map_enter_done = false;
    // parked: フィールドへ戻る切り替えを差し込みで止め、タブが待機にいる。
    // parked_ready: そのうえでメニュー・チャットが消えた（後始末をしてよい）。
    bool parked = false, parked_ready = false;
    // ほかの画面を閉じる手順（キーボードの閉じる要求 → 0x20 → 画面が消えたら 0x20 を下ろす）の判断に使う。
    bool other_close_ready = false, keyboard_open = false, close_requested = false, screen_gone = false;
};
// PC 試験でも同じ解釈を使うため、読む値と判断を分ける。
struct BottomScreenImage {
    std::uint32_t room = 0, flags = 0, calc_adjustor = 0;
    std::uintptr_t calc = 0, chat_calc = 0, keyboard_calc = 0;
    std::uint32_t chat_adjustor = 0, keyboard_adjustor = 0;
    std::uintptr_t keyboard = 0, chat_keyboard = 0;
    std::uint16_t shown = 0, moving = 0;
    bool chat = false, input_enabled = false, held = false;
    std::uint8_t transition_a = 0, transition_b = 0;
    std::uint8_t menu_state = 1, tab_command = 11, map_command = 2, other_command = 2;
    bool manager = false, tab = false, map = false, other = false, screen_list_empty = true;
};
struct BottomScreenCommands {
    std::uint8_t *tab = nullptr, *map = nullptr, *other = nullptr;
    bool map_present = false, other_present = false;
};
BottomScreenSnapshot DecodeBottomScreen(const BottomScreenImage &);
void HideBottomScreen(const BottomScreenCommands &);
BottomScreenSnapshot ReadBottomScreen();
void HideBottomScreen();
void RestoreBottomScreen();
void CloseBottomMenu();
void CloseBottomChat();
void CloseBottomChat(std::uint8_t &result, std::uint32_t &flags);
// ほかの画面を閉じる。キーボードはゲームの閉じる要求（仮想表 +68、チャットの親が使う物）で閉じる。
// 画面は 0x20（下の画面へ閉じる知らせ）で、プレイヤーが取り消した時と同じ経路で閉じる。
// 画面が消えても 0x20 が残る画面（カタログ）があるので、消えたら自分が立てた 0x20 を下ろす。
void CloseBottomKeyboard();
void RequestBottomScreenClose();
void ClearBottomScreenClose();
void BottomScreenWait(unsigned milliseconds);

// フィールドの下画面へ戻る切り替えの差し込み。
// ゲームはチャット・メニューの終わり、メニューアウト、タブ命令 2 のどれでも、タブを
// 「地図同期タブ入場」へ切り替え、その入口が部屋に合わせて地図か部屋の画面とタブを出す。
// 印が立っている間はこの切り替えを「待機」（何もしない状態）に替え、地図を出さずに止める。
// 起動時に導入する（ゲームのスレッドからは導入しない）。
bool WireFieldReturnHold();
void ShutdownFieldReturnHold();
// 以下はゲームのスレッド（毎フレームの接続）から呼ぶ。
void HoldFieldReturn(bool on);
// 止めた切り替えを、ゲームの元の切り替えでやり直す（地図・部屋の画面とタブが入場する）。
void ResumeFieldReturn();
// 止めてメニュー・チャットが消えたら、止めた先で入るはずだった状態 7 の後始末（終了の要求 0x20 の解除など）を
// 入場だけ抜いて行い、タブ選択へ移す。その後は従来の貸し出しと同じ（タブが静止したら、残った上の段のタブ・地図を
// 従来の退場で引っ込めて貸し、戻す時はタブ命令 2）。地図の入場だけが起きない。
void SettleParkedField();
} // namespace gohan::game
