#pragma once
#include "game/chat_conversion.hpp"
#include <cstdint>
#include <span>

// 普通のチャットの入力欄で漢字変換をするための窓口。フックは chat.hpp の Wire が入れる。
// 入力欄を書き換えるのは、キーボードの入力待ちの中だけ。使う側は依頼を 1 つ置き、受け取られるのを待つ。
// 全部ゲームのスレッド。
namespace gohan::game::chat::edit {
enum class Request { None, Begin, Apply, Enter };
// 偽の間、フックは元の処理をそのまま通す（背面も元の大きさに戻す）。
void Enable(bool on);
bool Ready();  // チャットのフックが入っている
bool Paused(); // ほかの見張りがキーボードを止めている
bool Pending();
// 前の依頼がまだなら false。
bool Post(Request request);
bool PostApply(std::span<const char16_t> text);
// 受け取られていない依頼を捨て、変換も終える。
void Cancel();

std::uint32_t TargetKey();
Conversion::State Current();
Conversion::Start BeginResult(); // 最後に受け取られた Begin の結果
std::span<const char16_t> Reading();
bool TakeReverted();

// 開閉のアニメで、キーボードが下へずれている画素数。
int Shift();
// キーボードの背面を、候補欄の行まで伸ばしてある。
bool PanelExtended();
} // namespace gohan::game::chat::edit
