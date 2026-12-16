#include "game/choice_window.hpp"
#include "game/heap.hpp"
#include "game/write_log.hpp"
#include <array>
#include <cstring>

namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
// 窓の更新の間だけ、メニューの管理役のボタンの欄（+72 押した瞬間・+80 リピート）にこの値を入れる。
constexpr unsigned MenuPadTrigger = 72, MenuPadRepeat = 80;
constexpr std::uint32_t MenuKeyA = 0x1u | 0x4u, MenuKeyB = 0x2u | 0x8u;
constexpr std::uint32_t MenuKeyUp = 0x400u, MenuKeyDown = 0x800u, MenuKeyLeft = 0x1000u, MenuKeyRight = 0x2000u;
// リピートはゲームの設定と同じ: 十字だけ、押して 20 フレーム目から 5 フレームごと。
constexpr std::uint32_t MenuRepeatMask = 0x77F00u, MenuRepeatDelay = 20, MenuRepeatEvery = 5;
std::uint32_t MenuKeys(const ChoiceWindow::Keys &k) {
    return (k.a ? MenuKeyA : 0) | (k.b ? MenuKeyB : 0) | (k.up ? MenuKeyUp : 0) | (k.down ? MenuKeyDown : 0) |
           (k.left ? MenuKeyLeft : 0) | (k.right ? MenuKeyRight : 0);
}
// 文字箱の書体で文字列の幅を測る（折り返し無し。ゲームの選択肢が行の幅を決める時と同じ）。
float MeasureText(NwLytTextBox *box, const std::uint16_t *text, unsigned length) {
    alignas(8) std::uint8_t bytes[0x74]{};
    auto *writer = reinterpret_cast<NwFontTextWriter *>(bytes);
    CALL(nwfont_TextWriter_Ctor)(writer);
    writer->font = box->font;
    CALL(nwfont_CharWriter_RecomputeScale)(writer, box->font_width, box->font_height);
    writer->line_spacing = box->line_space;
    writer->char_spacing = box->char_space;
    std::uint32_t no_limit = 0x7F7FFFFFu; // 折り返しの幅 = float の最大
    std::memcpy(&writer->width_limit, &no_limit, 4);
    const float w = CALL(nwfont_TextWriter_CalcStringWidth)(writer, text, int(length));
    CALL(nwfont_TextWriter_Dtor)(writer);
    return w;
}
} // namespace

void LinkLowerLayout(SsysMaLayoutNode *node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr || !node) return;
    for (auto *p = mgr->bottom.head; p; p = p->next) if (p == node) return;
    node->prev = node->next = nullptr;
    CALL(ssys_ma_lyt_LayoutMgr_AddLayout)(mgr, node, 1);
}
void UnlinkLayout(SsysMaLayoutNode *node) {
    auto *mgr = *reinterpret_cast<g_LayoutMgr_t *>(g_LayoutMgr_addr);
    if (!mgr || !node) return;
    for (auto *list : {&mgr->top, &mgr->bottom})
        for (auto *p = list->head; p; p = p->next) if (p == node) {
            if (node->prev) node->prev->next = node->next; else list->head = node->next;
            if (node->next) node->next->prev = node->prev; else list->tail = node->prev;
            node->prev = node->next = nullptr;
            return;
        }
}

bool ChoiceWindow::LoadStep() {
    if (!made_) { CALL(ItemSelectWindow_Ctor)(Window()); made_ = true; }
    if (!loaded_) loaded_ = CALL(ItemSelectWindow_LoadArcStep)(Window()) != 0;
    return loaded_;
}
bool ChoiceWindow::Build() {
    if (!loaded_ || built_) return built_;
    CALL(ItemSelectWindow_Build)(Window(), 0);
    built_ = true;
    for (unsigned i = 0; i < RowSlots; ++i) { // 行の文字箱に字の器を取る（文字は開くたびに入れる）
        NwLytTextBox *box;
        std::memcpy(&box, Window()->rows[i], 4);
        if (!box) return false;
        CALL(nwlyt_TextBox_AllocStringBuffer_0)(box, RowChars, box->batch ? box->batch->flags : 0);
    }
    return true;
}
bool ChoiceWindow::Busy() const {
    return built_ && !(Window()->calc_fn == ItemSelectWindow_Idle_Calc_addr && Window()->calc_adj == 0);
}
// 開く: 行ごとに文字・幅（文字箱と下線）・決定音を入れ、基準を置き、名前の欄を隠して開く。
bool ChoiceWindow::Open(std::span<const Row> rows, int cancel_row, float x, float y, float size, const Keys &held) {
    if (!built_ || Busy() || rows.empty() || rows.size() > RowSlots) return false;
    auto *w = Window();
    static const std::uint16_t empty[1] = {0};
    for (unsigned i = 0; i < RowSlots; ++i) {
        auto *row = w->rows[i];
        NwLytTextBox *box; NwLytPane *line;
        std::memcpy(&box, row + 0, 4);
        std::memcpy(&line, row + 4, 4);
        if (i >= rows.size()) { CALL(nwlyt_TextBox_SetString)(box, empty, 0, 0); continue; } // 文字が無い行は出ない
        const auto *text = reinterpret_cast<const std::uint16_t *>(rows[i].text);
        unsigned n = 0;
        while (text[n]) ++n;
        CALL(nwlyt_TextBox_SetString)(box, text, 0, n);
        const float width = MeasureText(box, text, n);
        box->pane.width = width;
        if (line) line->width = width;
        std::memcpy(row + 8, &rows[i].sound, 4);
    }
    w->pos[0] = x; w->pos[1] = y; w->pos[2] = 0.0f;
    std::memcpy(anchor_ + 72, &size, 4);
    std::memcpy(anchor_ + 76, &size, 4);
    w->base_pane = anchor_;
    CALL(ItemSelectWindow_SetNameVisible)(w, 0);
    w->restore_hand_on_close = 0; // 閉じた後に手のカーソルを出さない
    CALL(ItemSelectWindow_Open)(w, cancel_row);
    row_count_ = unsigned(rows.size());
    previous_ = MenuKeys(held);
    decided_ = -1;
    for (auto &h : hold_) h = 0;
    return true;
}
void ChoiceWindow::Close() {
    if (!Busy() || Window()->calc_fn == ItemSelectWindow_SelectOut_Calc_addr) return;
    CALL(ItemSelectWindow_ChangeState)(Window(), ItemSelectWindow_SelectOut_Calc_addr, 0);
}
// 行が決まったら閉じ始め、取消でなければ行を渡す。
void ChoiceWindow::Step(const Keys &keys, const NativeTouch *touch) {
    if (!Busy()) return;
    const std::uint32_t held = MenuKeys(keys), trigger = held & ~previous_;
    std::uint32_t repeat = 0;
    for (unsigned i = 0; i < 32; ++i) {
        const std::uint32_t bit = 1u << i;
        if (!(held & bit)) { hold_[i] = 0; continue; }
        const std::uint32_t c = hold_[i];
        if ((MenuRepeatMask & bit) && (c == MenuRepeatDelay || (c > MenuRepeatDelay && (c - MenuRepeatDelay) % MenuRepeatEvery == 0)))
            repeat |= bit;
        hold_[i] = c + 1;
    }
    previous_ = held;
    const auto menu = *reinterpret_cast<const std::uintptr_t *>(g_BsMenuMgr_addr);
    {
        WriteLog<3> log;
        if (menu && (touch || trigger || repeat)) {
            log.Write(reinterpret_cast<std::uint32_t *>(menu + MenuPadTrigger), trigger);
            log.Write(reinterpret_cast<std::uint32_t *>(menu + MenuPadRepeat), repeat);
        }
        if (touch) log.Write(reinterpret_cast<std::array<std::uint8_t, 40> *>(g_TouchState_addr), EncodeNativeTouch(*touch));
        CALL(ItemSelectWindow_Update)(Window());
        log.Restore();
    }
    auto *w = Window();
    if (w->calc_fn == ItemSelectWindow_Decided_Calc_addr && w->calc_adj == 0) {
        const int row = w->result_row;
        const bool cancelled = w->cancelled != 0;
        CALL(ItemSelectWindow_ChangeState)(w, ItemSelectWindow_SelectOut_Calc_addr, 0);
        if (!cancelled && row >= 0 && unsigned(row) < row_count_) decided_ = row;
    }
}
void ChoiceWindow::Reset() {
    if (made_) {
        if (built_) CALL(ssys_ma_lyt_Layout_UnbindAllAnimations)(Layout());
        CALL(ItemSelectWindow_Dtor)(Window());
    }
    made_ = loaded_ = built_ = false;
    decided_ = -1; previous_ = 0; row_count_ = 0;
    for (auto &h : hold_) h = 0;
}

// ---- 二択 ----
namespace {
constexpr std::uint32_t ConfirmFree = 0x40000, ConfirmContiguous = 0x20000; // 窓を作る前に要る空き
constexpr unsigned ConfirmWait = 120, ConfirmRetire = 3;
constexpr std::uint32_t CancelSound = 0x01000392;
constexpr float ConfirmAnchor = 20.0f;
} // namespace
bool ConfirmChoice::Open(float x, float y, const char16_t *action, std::uint32_t sound) {
    if (Busy() || !action || !action[0]) return false;
    action_ = action; sound_ = sound; x_ = x; y_ = y;
    wanted_ = true; opened_ = shown_ = false; wait_ = 0;
    result_ = Result::None;
    return true;
}
void ConfirmChoice::Step(bool valid, const ChoiceWindow::Keys &keys, bool touching, int tx, int ty) {
    if (!Busy()) return;
    const auto cancel = [this] { if (wanted_) result_ = Result::No; wanted_ = false; window_.Close(); };
    if (!valid) { cancel(); result_ = Result::No; }
    if (wanted_ && !opened_) {
        bool ready = window_.Built();
        if (!ready) {
            const bool room = window_.Loading() ||
                              heap::Measure(heap::Kind::Resource, 0x80).Allows(ConfirmFree, ConfirmContiguous);
            if (room && window_.LoadStep()) {
                ready = window_.Build();
                if (!ready) cancel(); // 行の部品が無い
            }
        }
        if (!ready) { if (++wait_ > ConfirmWait) cancel(); }
        else {
            const ChoiceWindow::Row rows[] = {{action_, sound_}, {u"やめる", CancelSound}};
            opened_ = window_.Open(rows, 1, x_, y_, ConfirmAnchor, keys);
            if (!opened_) cancel();
            touch_ = {};
            touch_blocked_ = touching; // 開いた時の指は、離してから使う
            wait_ = 0;
        }
        if (wanted_ && !opened_) return;
    }
    if (window_.Busy()) {
        shown_ = true;
        if (!touching) touch_blocked_ = false;
        touch_.Step(tx, ty, touching && !touch_blocked_);
        window_.Step(keys, &touch_);
        LinkLowerLayout(window_.Layout());
        if (const int row = window_.TakeDecision(); row >= 0 && wanted_) { result_ = row == 0 ? Result::Yes : Result::No; wanted_ = false; }
        wait_ = 0;
        return;
    }
    if (wanted_ && !shown_ && ++wait_ <= ConfirmWait) return; // 開き始めるのを待つ
    // 取消・窓の外のタッチは行を渡さずに閉じ終わる。
    if (wanted_) { result_ = Result::No; wanted_ = false; }
    if (window_.Loading() && !window_.LoadStep()) return; // 読み込み係が書く先を残す。読み終えたら壊す
    retiring_ = true;
    if (++wait_ < ConfirmRetire) return; // 描くのをやめてから数フレーム後に壊す
    UnlinkLayout(window_.Layout());
    window_.Reset();
    retiring_ = opened_ = false;
    wait_ = 0;
}
void ConfirmChoice::Shutdown() {
    wanted_ = opened_ = retiring_ = false;
    result_ = Result::None;
    if (!window_.Loading()) UnlinkLayout(window_.Layout());
}
#undef CALL
} // namespace gohan::game
