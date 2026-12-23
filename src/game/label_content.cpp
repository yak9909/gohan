#include "game/label_content.hpp"
#include "game/panel_math.hpp"
#include "core/utf.hpp"
#include <algorithm>
namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
void Scale(NwLytPane *p, float x, float y) {
    if (!p) return;
    p->scale[0] = x; p->scale[1] = y; p->flags &= ~0x30u;
}
// 色（0xRRGGBB）。箱はマテリアル色 [0]（暗）と [1]（明）を明るさで混ぜる。文字は文字色の上下 2 つ。
constexpr std::uint32_t BoxDark = 0x5AAAE6, BoxLight = 0xD2F0FF, TextColour = 0x0F4C8A;
constexpr std::uint32_t AlertDark = 0xE04848, AlertLight = 0xFFD4D4, AlertText = 0xA01818;
// マテリアル色の 1 語は R, G, B, A の順のバイト。アルファは残す。
void SetRgb(unsigned &colour, std::uint32_t rgb) {
    colour = (colour & 0xFF000000u) | ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16);
}
}
bool LabelContent::Set(std::vector<LabelLine> lines, Placement placement) {
    if (boxes_ || lines.size() > 8) return false;
    lines_ = std::move(lines); placement_ = placement; return true;
}
void LabelContent::Paint(Box &b, bool alert) {
    const std::uint32_t text = alert ? AlertText : TextColour;
    SetRgb(b.text->top_color, text); SetRgb(b.text->bottom_color, text);
    b.text->top_color |= 0xFF000000u; b.text->bottom_color |= 0xFF000000u;
    b.text->dirty |= 1;
    if (auto *m = b.base->material) {
        SetRgb(m->colors[0], alert ? AlertDark : BoxDark);
        SetRgb(m->colors[1], alert ? AlertLight : BoxLight);
        m->flags &= ~4u; // GPU へ送り直させる
    }
}
// 文字を書き、幅を見積もって箱と影を伸ばす（置く場所は Arrange）。
void LabelContent::Write(Box &b, const LabelLine &line) {
    char16_t utf[MaxChars + 1]{};
    const auto len = std::min<unsigned>(core::ToUtf16(line.text, utf, MaxChars + 1).written, MaxChars);
    CALL(nwlyt_TextBox_SetString)(b.text, reinterpret_cast<const std::uint16_t *>(utf), 0, len);
    b.text->dirty |= 1;
    b.width = LabelWidth(LabelTextWidth(utf, len));
    Scale(&b.base->pane, b.width / 98, 1); Scale(&b.shadow->pane, b.width / 98, 1);
    // 文字の枠: 中央揃えは左右 8。左揃えは余白の半分ずつを左右に取る（箱の丸い端に文字が掛からないように）。
    lyt::SetSize(&b.text->pane, placement_ == Placement::BottomLeft ? b.width - 60 : b.width - 16, b.text->pane.height);
    Paint(b, line.alert);
}
// 段ごとに上画面の左上から横に並べる。
void LabelContent::Arrange() {
    // 左の余白は 8（上画面 −200 + 8、下画面 −160 + 8）。
    float left[8]; std::fill_n(left, 8, placement_ == Placement::BottomLeft ? -152.0f : -192.0f);
    for (unsigned i = 0; i < built_; ++i) {
        auto &b = boxes_[i]; const unsigned row = std::min(lines_[i].row, 7u);
        auto *all = b.layout.Find("N_all"); Scale(all, 0.72f, 0.72f);
        const float cx = left[row] + b.width * 0.72f / 2;
        const float cy = 96 + 16 * (1 - 0.72f) - row * 36 * 0.72f;
        lyt::SetPosition(all, cx - 0.72f * (b.bell_x - 59), cy - 0.72f * (b.bell_y - 6));
        left[row] = LabelNext(left[row], b.width);
    }
}
bool LabelContent::Retext(const std::vector<LabelLine> &lines) {
    if (!boxes_ || built_ != lines_.size() || lines.size() != lines_.size()) return false;
    for (unsigned i = 0; i < lines.size(); ++i) if (lines[i].row != lines_[i].row) return false;
    for (unsigned i = 0; i < lines.size(); ++i) {
        if (lines[i].text != lines_[i].text) Write(boxes_[i], lines[i]);
        else if (lines[i].alert != lines_[i].alert) Paint(boxes_[i], lines[i].alert);
    }
    lines_ = lines;
    Arrange();
    return true;
}
PanelBuild LabelContent::Build() {
    if (!arc_.LoadStep("Layout/Menu/time_bel_win.arc")) return PanelBuild::Pending;
    if (!boxes_) boxes_.reset(new Box[lines_.size()]);
    while (built_ < lines_.size()) {
        auto &b = boxes_[built_]; auto &layout = b.layout;
        if (!layout.Build(arc_, "time_bel_win.bclyt", 0x5510, 0x80) ||
            !b.motion.Load(layout, arc_, "time_bel_win_in.bclan", "time_bel_win_out.bclan", "G_bell_00"))
            return PanelBuild::Failed;
        auto *text = CALL(SsysMaLayoutNode_FindTextBox)(layout.Node(), "T_bell_00");
        auto *base = layout.Find("P_bell_base"), *shadow = layout.Find("P_bell_sh");
        auto *bell = layout.Find("N_bell"), *all = layout.Find("N_all");
        if (!text || !base || !shadow || !bell || !all) return PanelBuild::Failed;
        lyt::SetVisible(layout.Find("N_time"), false);
        for (const char *name : {"P_bell_icn_sh", "P_bell_icon", "P_mld_icn_sh", "P_mdl_icon",
                                 "P_cin_icn_sh", "P_cin_icon", "P_ticket_ico_sh", "P_ticket_icon"})
            lyt::SetVisible(layout.Find(name), false);
        const auto *mgr = *reinterpret_cast<g_FontMgr_t *>(g_FontMgr_addr);
        text->font = CALL(Font_GetLoadedFont)(const_cast<void *>(mgr), 0);
        // 器は最大の文字数で取る（出したまま書き換えるため）。
        CALL(nwlyt_TextBox_AllocStringBuffer_0)(text, MaxChars, text->batch ? text->batch->flags : 0);
        text->pane.base_position = (text->pane.base_position & 0xF0u) | 4u;
        text->text_position = placement_ == Placement::BottomLeft ? 3 : 4; // 横 0 = 左 / 1 = 中央、縦 1 = 中央
        lyt::SetPosition(&text->pane, -43, 12);
        // 文字はマテリアルの色 [1]（素は茶）で塗られるので白にし、文字色 2 つで色を決める。
        if (auto *m = text->material) { m->colors[1] |= 0x00FFFFFFu; m->flags &= ~4u; }
        b.text = text;
        b.base = reinterpret_cast<NwLytPicture *>(base); b.shadow = reinterpret_cast<NwLytPicture *>(shadow);
        Write(b, lines_[built_]);
        // 入場し終えた位置を基準として左上に並べる。
        alignas(8) UiAnim pose{}; CALL(UiAnim_Ctor)(&pose);
        if (!CALL(UiAnim_Load)(&pose, "time_bel_win_in.bclan", arc_.Reader())) {
            CALL(UiAnim_Dtor)(&pose); return PanelBuild::Failed;
        }
        void *group = CALL(SsysMaLayoutNode_FindGroup)(layout.Node(), "G_bell_00");
        CALL(vc_ACSYSTEM_DATA1)(layout.Node(), &pose, group, false);
        CALL(UiAnim_SetFrame)(&pose, std::max(0.0f, pose.total_frames - 1));
        layout.Node()->vptr->calculate(layout.Node());
        b.bell_x = bell->translate[0]; b.bell_y = bell->translate[1];
        CALL(vc_DATA3)(layout.Node(), &pose, group, false); CALL(UiAnim_Dtor)(&pose);
        ++built_;
    }
    Arrange();
    return PanelBuild::Ready;
}
void LabelContent::Show(bool shown) { for (unsigned i = 0; i < built_; ++i) boxes_[i].motion.Show(shown); }
void LabelContent::Update() { for (unsigned i = 0; i < built_; ++i) boxes_[i].motion.Step(); }
bool LabelContent::Finished() const {
    for (unsigned i = 0; i < built_; ++i) if (!boxes_[i].motion.Done()) return false;
    return true;
}
void LabelContent::Draw() {
    const bool bottom = placement_ == Placement::BottomLeft;
    for (unsigned i = 0; i < built_; ++i) {
        // 箱の bclyt は上画面（400 幅）用。下画面に出す時は正射影の幅を 320 にする（横が縮んで中心へ寄らないように）。
        if (bottom) boxes_[i].layout.Node()->width = 320.0f;
        boxes_[i].layout.Commit(bottom ? 1 : 0);
    }
}
void LabelContent::Detach() { if (boxes_) for (unsigned i = 0; i < lines_.size(); ++i) boxes_[i].layout.Detach(); }
void LabelContent::Reset() {
    Detach();
    if (boxes_) for (unsigned i = 0; i < lines_.size(); ++i) {
        boxes_[i].motion.Reset(); boxes_[i].layout.Reset();
    }
    boxes_.reset(); arc_.Reset(); built_ = 0; std::vector<LabelLine>().swap(lines_);
    placement_ = Placement::TopRows;
}
#undef CALL
}
