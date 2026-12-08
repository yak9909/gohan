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
};
// PC 試験でも同じ解釈を使うため、読む値と判断を分ける。
struct BottomScreenImage {
    std::uint32_t room = 0, flags = 0, calc_adjustor = 0;
    std::uintptr_t calc = 0, chat_calc = 0, keyboard_calc = 0;
    std::uint32_t chat_adjustor = 0, keyboard_adjustor = 0;
    std::uintptr_t keyboard = 0, chat_keyboard = 0;
    std::uint16_t shown = 0, moving = 0;
    bool chat = false, input_enabled = false;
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
void BottomScreenWait(unsigned milliseconds);
} // namespace gohan::game
