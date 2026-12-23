#pragma once
#include "game/patch_set.hpp"
#include <cstddef>

// 普通のチャットの入力欄と、キーボードのフック。
// キーボードの待ち・字の入力・後退・キーの更新の 4 か所に入れ、使う機能が登録した処理を呼ぶ。送信には触れない。
// フックの中はゲームのスレッド。登録は Wire より前（起動時）に済ませる。
namespace gohan::game::chat {
// キーボードの待ちを見張る。wait が true を返したら、送信・取消などのボタンの押下を消し、元の処理を呼ばない。
// paused が true の間は、字の入力・後退をしない。漢字変換の窓口は chat_edit.hpp。
struct KeyboardFilter {
    bool (*wait)();
    bool (*paused)();
};
bool AddKeyboardFilter(const KeyboardFilter *filter);
// 起動時（ゲームを止めた間）に呼ぶ。
Result Wire();
void Shutdown();

// 以下はゲームのスレッドから。
// 普通のチャットが開いていて、入力欄が共通の器に結ばれている。
bool Open();
// 入力欄の文字（1〜32 字）を UTF-8 で。開いていない・空・壊れている時は false。
bool ReadText(char *out, std::size_t capacity);
// 入力欄を置き換え、カーソルを末尾へ。text が null なら空にする。
void SetText(const char16_t *text);
// キーボードの取消のボタンと同じく知らせる（チャットが自分で閉じる）。開いていない・キーボードが入力待ちでない
// （閉じ始めている等）時は何もせず false。
bool Cancel();
// チャットの窓とキーボードが消えた（閉じ終わった）。
bool Retired();
} // namespace gohan::game::chat
