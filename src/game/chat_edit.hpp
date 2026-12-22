#pragma once
#include "game/chat_conversion.hpp"
#include <cstdint>
#include <span>

// 普通のチャットの入力欄で漢字変換をするための窓口。フックは chat.hpp の Wire が入れる。
// 入力欄を書き換えるのは、キーボードの入力待ちの中だけ。使う側は依頼を 1 つ置き、受け取られるのを待つ。
// 全部ゲームのスレッド。
namespace gohan::game::chat::edit {
enum class Request { None, Begin, Apply, Enter, SelectAll, Deselect, Left, Right };
// 偽の間、フックは元の処理をそのまま通す（背面も元の大きさに戻す）。
// keys は入力待ちの中で毎フレーム呼ばれる。真の間は、押したボタンを送信・取消などへ渡さない（依頼は実行する）。
void Enable(bool on, bool (*keys)() = nullptr);
// 有効な間、かなの配列で打った字も未確定にする。Enable が真の間だけ効く。
void Compose(bool on);
bool Ready();  // チャットのフックが入っている
bool Paused(); // ほかの見張りがキーボードを止めている
bool Pending();
// 前の依頼がまだなら false。
bool Post(Request request);
bool PostApply(std::span<const char16_t> text);
// 受け取られていない依頼を捨て、変換も終える。
void Cancel();

bool AllSelected();
// ゲームのキーの絵を描ける。
bool KeyPictures();
std::uint32_t TargetKey();
Conversion::State Current();
bool Applied(); // 最後に頼んだ候補が入り切って、まだ確定していない
Conversion::Start BeginResult(); // 最後に受け取られた Begin の結果
std::span<const char16_t> Reading();
bool TakeReverted();

// 開閉のアニメで、キーボードが下へずれている画素数。
int Shift();
// キーボードの背面を、候補欄の行まで伸ばしてある。
bool PanelExtended();
} // namespace gohan::game::chat::edit
