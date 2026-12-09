#include "game/bottom_screen.hpp"
#include "game/generated/api.hpp"
namespace gohan::game {
BottomScreenSnapshot DecodeBottomScreen(const BottomScreenImage &s) {
    using namespace generated;
    BottomScreenSnapshot p;
    p.room = s.room;
    const bool menu_clear = s.menu_state == 1 && s.screen_list_empty &&
        !(s.flags & (MenuFlags_EnterStarted | MenuFlags_EnterDone | MenuFlags_CloseRequested));
    const bool chat_clear = !s.chat && !s.keyboard;
    p.menu_open = !menu_clear || !chat_clear;
    p.map_enter_done = s.flags & MenuFlags_MapEnterDone;
    if (!s.manager || !s.tab) return p;
    p.available = true;
    p.map_present = s.map; p.other_present = s.other; p.tabs_present = s.shown != 0;
    // 下位のビットは静止中も残る。遷移を示す上位ビットと二つの待機値を見る。
    const bool still = s.input_enabled && !(s.moving & 0x8000) && !s.transition_a && !s.transition_b && !s.calc_adjustor;
    p.tab_settled = still && s.calc == BsMenuTab_TabSelectUpdate_addr;
    // 待機はゲーム自身も使う（下画面を占有する画面の間）。差し込みで止めた時だけ数える。
    p.parked = s.held && s.calc == BsMenuTab_WaitUpdate_addr && !s.calc_adjustor;
    // メニューアウト・メニューの終わりは 18 へ入る前に 0x20 を立て、下ろすのは止めた先の状態 7 なので、0x20 は見ない。
    const bool parked_menu_clear = s.menu_state == 1 && s.screen_list_empty &&
        !(s.flags & (MenuFlags_EnterStarted | MenuFlags_EnterDone));
    // タブ・地図が残っていてもよい（後始末で従来の退場を出す）。
    p.parked_ready = p.parked && parked_menu_clear && chat_clear;
    p.tab_command_consumed = s.tab_command == 11;
    // 退場後は部屋側の受付保留を待たない。
    p.commands_consumed = p.tab_command_consumed && s.map_command == 2;
    p.field_ready = p.tab_settled && p.commands_consumed && s.other_command == 2 &&
        menu_clear && chat_clear && s.input_enabled;
    p.menu_close_ready = p.tab_settled && p.tab_command_consumed && chat_clear &&
        s.menu_state == 1 && !s.screen_list_empty && (s.shown & 0x400) &&
        !s.map && !s.other && !(s.flags & MenuFlags_CloseRequested);
    p.chat_close_ready = still && p.tab_command_consumed && s.calc == BsMenuTab_WaitChatEndUpdate_addr &&
        s.chat && s.keyboard && s.chat_keyboard == s.keyboard &&
        s.chat_calc == ChatWindow_ConsumeInputResult_addr && !s.chat_adjustor &&
        s.keyboard_calc == BsSkb_Wait_Calc_addr && !s.keyboard_adjustor &&
        !(s.flags & MenuFlags_CloseRequested);
    // ほかの画面（カタログ・ソパカなど、チャットでも戻るのタブのあるメニューでもない物）。
    // キーボードがあれば入力待ちで静止している時だけ。タブが動いている間は出さない。
    const bool tab_still = !(s.moving & 0x8000) && !s.transition_a && !s.transition_b && !s.calc_adjustor;
    const bool screen_open = s.menu_state != 1 || !s.screen_list_empty ||
        (s.flags & (MenuFlags_EnterStarted | MenuFlags_EnterDone));
    const bool keyboard_still = !s.keyboard || (s.keyboard_calc == BsSkb_Wait_Calc_addr && !s.keyboard_adjustor);
    p.keyboard_open = s.keyboard != 0;
    p.close_requested = s.flags & MenuFlags_CloseRequested;
    p.other_close_ready = tab_still && p.tab_command_consumed && !s.chat && screen_open && keyboard_still &&
        !p.close_requested && !p.menu_close_ready && !p.chat_close_ready;
    // 0x20 は見ない（閉じたのに残る画面がある）。
    p.screen_gone = s.menu_state == 1 && s.screen_list_empty &&
        !(s.flags & (MenuFlags_EnterStarted | MenuFlags_EnterDone)) && chat_clear;
    return p;
}
void HideBottomScreen(const BottomScreenCommands &c) {
    if (!c.tab) return;
    if (c.map && c.map_present) *c.map = 0;
    if (c.other && c.other_present) *c.other = 0;
    *c.tab = 7;
}
void CloseBottomChat(std::uint8_t &result, std::uint32_t &flags) {
    // 親が結果を消費する前に取消結果を置き、タブとキーボードにも終了を知らせる。
    result = 0;
    flags |= generated::MenuFlags_CloseRequested;
}
} // namespace gohan::game
