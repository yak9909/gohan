#pragma once
#include "game/patch_set.hpp"
#include <cstddef>

// 普通のチャットの入力欄と、キーボードのフック。
// 送信の結果を出す関数・戻りの待ち・キーボードの待ち・字の入力・後退・キーの更新の 6 か所に入れ、使う機能が登録した処理を呼ぶ。
// フックの中はゲームのスレッド。登録は Wire より前（起動時）に済ませる。
namespace gohan::game::chat {
enum class Take { NotCommand, Taken, Busy };
struct CommandClient {
    // 有効か。偽の間は入力欄を読まずに元の処理を通す。
    bool (*active)();
    // 「送信」の結果を出す時、入力欄の文字（UTF-8）を渡す。NotCommand なら普通に送る。
    // Taken なら入力欄を空にし、Busy なら残す。どちらも送らずキーボードの待ちへ戻る（チャットは閉じない）。
    Take (*send)(const char *text);
    // 戻りの待ち: 入力欄の文字がコマンドの間は、入力の制限（数字の制限など）を外して元の処理を呼ぶ。
    bool (*is_command)(const char *text);
};
// キーボードの待ちを見張る。wait が true を返したら、送信・取消などのボタンの押下を消し、元の処理を呼ばない。
// paused が true の間は、字の入力・後退をしない。漢字変換の窓口は chat_edit.hpp。
struct KeyboardFilter {
    bool (*wait)();
    bool (*paused)();
};
void SetCommandClient(const CommandClient *client);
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
