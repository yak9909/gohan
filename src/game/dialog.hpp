#pragma once
#include "game/choice_window.hpp"
#include <string_view>

// ゲームの確認の窓（後ろを暗くして、文とボタン 2 つを出す）。窓の本体をゲームの処理のまま動かすので、
// 出入り・音・ボタンの色と動き・触れ方・A と B・ふりがなと色は、全部ゲームの物。
// ゲームは窓を画面として開き、文を番号で渡す。ここでは画面を開かずに本体だけを持ち、番号の代わりに好きな文を流す。
// 全部ゲームのスレッドで触る。
namespace gohan::game {
class Dialog {
  public:
    enum class Answer : std::uint8_t { None, No, Yes }; // No: 左で B。Yes: 右で A
    static constexpr unsigned Commands = 0x8000;        // 窓とボタンが使う量
    static bool Wire(); // 使える版か
    enum class Load { Pending, Ready, Failed };
    Load LoadStep(std::uint8_t priority);
    // text は ScriptText の書き方で、3 行まで。ボタンの文は 15 字まで。
    void Open(std::u16string_view text, std::u16string_view no, std::u16string_view yes);
    bool Busy() const { return stage_ != Stage::Closed; }
    void SetInput(const MenuKeys &keys, bool touching, int x, int y) { input_.Set(keys, touching, x, y); } // Step の前に毎フレーム
    // 答え。ゲームと同じく、窓が消えてから渡す。受け取ったら消える。
    Answer TakeAnswer();
    void Dismiss(); // 答えなしで消す
    void Step();
    void Draw();
    void Detach();
    void Reset();

  private:
    enum class Stage : std::uint8_t { Closed, In, Wait, Out };
    template <class T> T &At(unsigned offset) { return *reinterpret_cast<T *>(window_ + offset); }
    generated::SsysMaLayoutNode *Layout() { return reinterpret_cast<generated::SsysMaLayoutNode *>(window_ + 4144); }
    void Leave();
    void Label(unsigned button, std::u16string_view text);
    alignas(8) std::uint8_t window_[6264]{}; // 窓の本体（6,260 B）
    generated::NwLytPane *body_ = nullptr;   // 出入りの動きが動かす部品
    struct { float translate[3], rotate[3]; } home_{}; // その、組んだ時の位置と角度
    WindowInput input_;
    Stage stage_ = Stage::Closed;
    Answer answer_ = Answer::None;
    std::uint8_t result_ = 2; // ゲームの「決めた結果」（0 = 左、1 = 右、2 = まだ）
    bool made_ = false, built_ = false, dismiss_ = false;
};
} // namespace gohan::game
