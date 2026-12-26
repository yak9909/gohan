#include "game/choice_list.hpp"
#include "game/game_sound.hpp"
#include "game/heap.hpp"
#include "game/hook_batch.hpp"
#include "game/lyt/arc_layout.hpp"
#include <algorithm>

namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
using Address = std::uintptr_t;
constexpr Address Construct = 0x0020A194, Assemble = 0x00209854, OpenList = 0x0020A0CC, UpdateList = 0x00209BC0, ChangeState = 0x008168FC,
                  Destruct = 0x0020A394, ReleaseButton = 0x002CD684;
constexpr std::uint32_t Idle = 0x002088DC, Waiting = 0x00208A64, Decided = 0x002093A4, Leaving = 0x00208C10; // 状態ごとの処理
constexpr CodeCheck Checks[] = {{Construct, 16, 0xD432AA9A}, {Assemble, 16, 0x2C0114D5}, {OpenList, 16, 0x15A3A504}, {UpdateList, 16, 0xC82E5AC3}, {ChangeState, 16, 0x87767A63},
                                {Destruct, 16, 0xA136A1AA}, {ReleaseButton, 16, 0xBD0BFEB2}, {Idle, 16, 0x1D6DF466}, {Decided, 16, 0xE9643F69}, {Leaving, 16, 0xC1595674}};
constexpr Address SharedArc = 0x00AB8188; // 会話の選択肢の資源。ゲームが起動の時に読み、ずっと持っている
constexpr int Talk = 0;                   // 見た目の種類（会話の選択肢）
constexpr unsigned Rows = 1084, Shadows = 1180, RowStep = 16; // 行ごと: 文・ふりがな・下線・決定音／影の文・影のふりがな
constexpr unsigned ResultRow = 1284, Button = 2912, HandShown = 64;
constexpr std::uint32_t CommandFree = 0x12000, CommandRun = 0x9000;
bool ready = false;
void Set(NwLytTextBox *box, const std::u16string &text) {
    if (box) CALL(nwlyt_TextBox_SetString)(box, reinterpret_cast<const std::uint16_t *>(text.c_str()), 0, unsigned(text.size()));
}
std::uint8_t *Hand() {
    const auto menu = *reinterpret_cast<const Address *>(g_BsMenuMgr_addr);
    return menu ? reinterpret_cast<std::uint8_t *>(menu + HandShown) : nullptr;
}
} // namespace

bool ChoiceList::Wire() { return ready = VerifyNative(Checks); }
void ChoiceList::Prepare(std::vector<std::u16string> rows, int cancel_row) {
    rows_ = std::move(rows);
    for (auto &row : rows_) if (row.size() > RowChars) row.resize(RowChars);
    cancel_ = cancel_row;
    decided_ = -1;
    failure_ = "";
}
void ChoiceList::SetInput(const ChoiceWindow::Keys &keys, bool touching, int x, int y) {
    keys_ = keys; touching_ = touching; x_ = x; y_ = y;
}
PanelBuild ChoiceList::Build() {
    if (built_) return PanelBuild::Ready;
    if (!ready) return Fail("この版では使えません");
    if (rows_.empty() || rows_.size() > RowSlots || !*reinterpret_cast<const std::uint32_t *>(SharedArc) || !Hand()) return Fail("一覧を出せませんでした");
    if (!heap::LayoutReserveLeft() || !heap::Measure(heap::Kind::Command, 0x80).Allows(CommandFree, CommandRun)) return Fail("一覧を出すメモリが足りません");
    reinterpret_cast<void *(*)(void *)>(Construct)(window_);
    made_ = true;
    if (!reinterpret_cast<int (*)(void *, int)>(Assemble)(window_, Talk) || !Fill()) return Fail("一覧を組み立てられませんでした");
    built_ = true;
    return PanelBuild::Ready;
}
bool ChoiceList::Fill() {
    for (unsigned i = 0; i < RowSlots; ++i) {
        auto *text = At<NwLytTextBox *>(Rows + i * RowStep), *shadow = At<NwLytTextBox *>(Shadows + i * RowStep);
        auto *line = At<NwLytPane *>(Rows + i * RowStep + 8);
        if (!text || !line) return false;
        for (auto *box : {text, shadow}) if (box) CALL(nwlyt_TextBox_AllocStringBuffer_0)(box, RowChars, box->batch ? box->batch->flags : 0);
        for (const unsigned ruby : {Rows + i * RowStep + 4, Shadows + i * RowStep + 4}) Set(At<NwLytTextBox *>(ruby), {});
        const auto row = i < rows_.size() ? rows_[i] : std::u16string(); // 文が無い行は出ない
        Set(text, row);
        Set(shadow, row);
        if (row.empty()) continue;
        const float width = lyt::TextWidth(text, reinterpret_cast<const std::uint16_t *>(row.c_str()), unsigned(row.size()));
        text->pane.width = width;
        line->width = width;
        if (shadow) shadow->pane.width = width;
        At<std::uint32_t>(Rows + i * RowStep + 12) = int(i) == cancel_ ? sound::Cancel : sound::Decide;
    }
    return true;
}
void ChoiceList::Show(bool shown) {
    if (!built_) return;
    shown_ = shown;
    if (shown && !opened_) {
        if (auto *hand = Hand()) hand_ = *hand;
        reinterpret_cast<void (*)(void *, int)>(OpenList)(window_, cancel_);
        pad_.Begin(keys_); // 開いた時に押していた物は、離すまで使わない
        touch_ = {};
        touch_blocked_ = true;
        opened_ = true;
    }
    if (!shown) decided_ = -1;
    if (!shown && opened_ && State() == Waiting) reinterpret_cast<void (*)(void *, std::uint32_t, int)>(ChangeState)(window_, Leaving, 0); // 出てくる途中なら、出終わってから
}
void ChoiceList::Update() {
    if (!built_) return;
    if (!touching_) touch_blocked_ = false;
    touch_.Step(x_, y_, touching_ && !touch_blocked_);
    const auto keys = pad_.Step(keys_);
    {
        NativeInputInjection inject;
        inject.Begin(touch_, keys.trigger, keys.repeat);
        reinterpret_cast<void (*)(void *)>(UpdateList)(window_);
    }
    if (State() != Decided) return;
    if (shown_) decided_ = At<int>(ResultRow);
    reinterpret_cast<void (*)(void *, std::uint32_t, int)>(ChangeState)(window_, Leaving, 0);
}
bool ChoiceList::Finished() const { return !built_ || !opened_ || State() == Idle; }
void ChoiceList::Draw() { if (built_) LinkLowerLayout(Layout()); }
void ChoiceList::Detach() { if (made_) UnlinkLayout(Layout()); }
void ChoiceList::Reset() {
    if (made_) {
        CALL(ssys_ma_lyt_Layout_UnbindAllAnimations)(Layout());
        reinterpret_cast<int (*)(void *)>(ReleaseButton)(window_ + Button);
        reinterpret_cast<void *(*)(void *)>(Destruct)(window_);
        if (auto *hand = Hand(); opened_ && hand) *hand = hand_;
    }
    std::fill(std::begin(window_), std::end(window_), std::uint8_t(0));
    made_ = built_ = opened_ = shown_ = false;
}
#undef CALL
} // namespace gohan::game
