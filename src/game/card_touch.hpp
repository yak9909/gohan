#pragma once
#include "game/card_native.hpp"
#include <cstdint>

namespace gohan::game::card::touch {
// 純正のボタンと同じく最初に触れた項目だけを捕まえる。外に出て戻ることはできる。
constexpr unsigned Mask(Field field) { return field == Field::None ? 0u : 1u << unsigned(field); }
inline constexpr unsigned DecideFrames = 11;
struct GestureOutput {
    Field paint = Field::None, decided = Field::None;
    bool deciding = false, focus = false, sound = false;
    unsigned frame = 0;
};
class Gesture {
  public:
    GestureOutput Step(Field hit, bool held, bool previous, unsigned available);
    void Reset() { captured_ = Field::None; hot_ = deciding_ = false; frame_ = 0; }
  private:
    Field captured_ = Field::None;
    bool hot_ = false, deciding_ = false;
    unsigned frame_ = 0;
};
struct Ink { float y; std::uint32_t top, bottom; };
// ゲームの文字選択窓の押下・決定の位置と色を、対象の文字の元の位置に対して使う。
Ink Feedback(bool deciding, unsigned frame);

bool Wire();
void RequestShutdown(); // atomicの受付停止だけ。
void Shutdown(); // 停止済みゲームの最終解除。
void SetAvailable(unsigned mask);
// ゲームのスレッドから毎フレーム呼ぶ。決定演出が終わった時だけ値を返す。
Field TakeSelection(std::uintptr_t &localPlayer);
bool BeginClose();
bool Healthy();
bool Busy();
bool Closed();
// 専用入力が終了した後、空になるまで再試行できる。
bool BeginReturn();
bool Returned();
// 開く前は捕捉・演出だけ取り消す。退場後は自分の空いたタブだけ普通に閉じる。
void Abort();
} // namespace gohan::game::card::touch
