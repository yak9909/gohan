#pragma once
#include "game/choice_window.hpp"
#include "game/panel_content.hpp"
#include <string>
#include <vector>

// ゲームの会話の選択肢（黒地に黄色い枠の一覧）を、会話なしで出す。行の選択・音・動き・大きさは窓が持つ。
// ゲームと同じく、窓の外のタッチでは閉じない。B は、取消の行を選んだ事になる。全部ゲームのスレッドで触る。
namespace gohan::game {
class ChoiceList final : public PanelContent {
  public:
    static constexpr unsigned RowSlots = 6, RowChars = 16;
    static bool Wire(); // 使える版か
    // 出す前に、行と取消の行を渡す。
    void Prepare(std::vector<std::u16string> rows, int cancel_row);
    void SetInput(const ChoiceWindow::Keys &keys, bool touching, int x, int y); // Update の前に毎フレーム
    int TakeDecision() { const int d = decided_; decided_ = -1; return d; }     // 決まった行（取消の行も）。無ければ −1
    const char *Failure() const { return failure_; }

    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override;
    void Draw() override;
    void Detach() override;
    void Reset() override;

  private:
    template <class T> T &At(unsigned offset) { return *reinterpret_cast<T *>(window_ + offset); }
    std::uint32_t State() const { return *reinterpret_cast<const std::uint32_t *>(window_ + 12); }
    generated::SsysMaLayoutNode *Layout() { return reinterpret_cast<generated::SsysMaLayoutNode *>(window_ + 36); }
    PanelBuild Fail(const char *why) { failure_ = why; return PanelBuild::Failed; }
    bool Fill(); // 行の文と幅
    alignas(8) std::uint8_t window_[4512]{}; // 窓の実体（4,504 B）
    std::vector<std::u16string> rows_;
    MenuPad pad_;
    NativeTouch touch_;
    ChoiceWindow::Keys keys_;
    bool touching_ = false, touch_blocked_ = true;
    int x_ = 0, y_ = 0, cancel_ = -1, decided_ = -1;
    std::uint8_t hand_ = 0; // 出す前の、手のカーソルの印
    bool made_ = false, built_ = false, opened_ = false, shown_ = false;
    const char *failure_ = "";
};
} // namespace gohan::game
