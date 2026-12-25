#include "game/grass_board.hpp"
#include "grass_layout.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace gohan::game::grass {
namespace {
using AskButton = lyt::CommonButton;
static_assert(std::size(layout::Buttons) == ButtonCount && layout::Marks == int(terrain::MaxMarks));
constexpr int AskLeft = 97, AskRight = 223, AskMiddle = 145; // 確認の窓のボタンの中心
constexpr int ArrowAt = layout::BarHalf + 13;                // 棒の中心から、矢印の中心まで
constexpr int FootTop = 207, ArrowReach = 13;
bool Inside(int x, int y, int left, int top, int width, int height) { return x >= left && x < left + width && y >= top && y < top + height; }
} // namespace
Part HitTest(int x, int y, bool ask) {
    using namespace layout;
    if (ask) {
        for (const auto &[centre, part] : {std::pair{AskLeft, Part::AskNo}, std::pair{AskRight, Part::AskYes}})
            if (Inside(x, y, centre - AskButton::Width / 2, AskMiddle - AskButton::Height / 2, AskButton::Width, AskButton::Height)) return part;
        return Part::None;
    }
    for (unsigned i = 0; i < ButtonCount; ++i) if (const auto &b = Buttons[i]; Inside(x, y, b.x, b.y, b.w, b.h)) return Part(i);
    if (Inside(x, y, MapX, MapY, MapW, MapH)) return Part::Map;
    if (y < FootTop) return Part::None;
    const int from = x - BarX;
    if (std::abs(from + ArrowAt) <= ArrowReach) return Part::Less;
    if (std::abs(from - ArrowAt) <= ArrowReach) return Part::More;
    return std::abs(from) < ArrowAt ? Part::Rail : Part::None;
}
int OpacityAt(float x) {
    const float t = std::clamp((x - float(layout::BarX - layout::BarTravel)) / float(2 * layout::BarTravel), 0.0f, 1.0f);
    return OpacityStep + int(t * float((100 - OpacityStep) / OpacityStep) + .5f) * OpacityStep;
}
float KnobAt(int opacity) { return float(layout::BarTravel) * (1 - 2 * float(opacity - OpacityStep) / float(100 - OpacityStep)); }
} // namespace gohan::game::grass

#ifdef GOHAN_DEV
#include "core/utf.hpp"
#include "game/grass_town.hpp"
#include "game/heap.hpp"
#include <cstdio>
#include <cstring>
#include <vector>

namespace gohan::game::grass {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr unsigned MainCommands = 0x18000, AskCommands = 0x4000, PartCommands = 2 * 0x1400 + 0x2000, CommandSpare = 0x8000, ResourceSpare = 0x10000;
constexpr std::uint8_t Priority = 0xFF;
constexpr unsigned BackFrames = 125; // 背景の 1 周はゲームと同じ
constexpr float MapCentreX = float(layout::MapX) + float(layout::MapW) / 2, MapCentreY = float(layout::MapY) + float(layout::MapH) / 2;
using Colour = std::uint8_t[4];

void Paint(NwLytPicture *p, unsigned index, const Colour &c) {
    if (!p || !p->material) return;
    std::memcpy(reinterpret_cast<std::uint8_t *>(p->material->colors) + 4 * index, c, 4);
    p->material->flags &= ~4u;
}
void Paint(NwLytPane *pane, const Colour &top, const Colour &bottom) {
    auto *box = reinterpret_cast<NwLytTextBox *>(pane);
    if (!box) return;
    std::memcpy(&box->top_color, top, 4);
    std::memcpy(&box->bottom_color, bottom, 4);
    box->dirty |= 1u;
}
float Ease(float t) { t = 1 - t; return 1 - t * t * t; }
} // namespace

NwLytPane *Board::Find(const char *format, int index) {
    char name[20];
    std::snprintf(name, sizeof(name), format, index);
    return main_.Find(name);
}
PanelBuild Board::Build() {
    if (*failure_) return PanelBuild::Failed;
    if (!assets_ || assets_->archive.empty()) return Fail("画面の部品がありません");
    if (!button_arc_.LoadStep(AskButton::ArcPath) || !scroll_arc_.LoadStep(lyt::ScrollBar::ArcPath)) return PanelBuild::Pending;
    if (!arc_.Ready()) {
        const auto bytes = std::uint32_t(assets_->archive.size()) + ResourceSpare;
        if (!heap::LayoutReserveLeft() || !heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, bytes) ||
            !heap::Measure(heap::Kind::Command, 0x80).Allows(MainCommands + AskCommands + PartCommands + CommandSpare, MainCommands))
            return Fail("画面を出すメモリが足りません。部屋を移ってから、もう一度開いてください");
        if (!arc_.Copy(assets_->archive.data(), assets_->archive.size(), true)) return Fail("画面の部品を読み込めませんでした");
        return PanelBuild::Pending;
    }
    if (!main_.Ready()) {
        if (!main_.BuildData(arc_, {std::begin(layout::Main), std::end(layout::Main)}, MainCommands, Priority)) return Fail("画面を組み立てられませんでした");
        return PanelBuild::Pending;
    }
    if (!heap::LayoutReserveLeft()) return Fail("画面を出すメモリが足りません。部屋を移ってから、もう一度開いてください");
    if (!ask_.BuildData(arc_, {std::begin(layout::Ask), std::end(layout::Ask)}, AskCommands, Priority)) return Fail("画面を組み立てられませんでした");
    for (const char *name : {"Back", "N_Map", "N_Tool", "N_Foot", "Town", "TownN", "Cells", "Grid", "Me", "Brush", "zmT", "szT", "opT"})
        if (!main_.Find(name)) return Fail("画面を組み立てられませんでした");
    for (unsigned i = 0; i < ButtonCount; ++i) {
        const auto *pane = main_.Find(layout::Buttons[i].name);
        if (!pane) return Fail("画面を組み立てられませんでした");
        rest_[i] = pane->translate[1];
    }
    constexpr float Middle = 120.0f - float(AskMiddle);
    if (!asks_[No].Build(button_arc_, "やめる", float(AskLeft) - 160, Middle, false, Priority) || !asks_[Yes].Build(button_arc_, "閉じる", float(AskRight) - 160, Middle, true, Priority))
        return Fail("ボタンを組み立てられませんでした");
    if (!scroll_.BuildWide(scroll_arc_, Priority, float(layout::BarHalf))) return Fail("スクロールバーを組み立てられませんでした");
    for (const auto &[name, text] : {std::pair{"Line0", "描いた草は、村に反映されません。"}, std::pair{"Line1", "このまま閉じますか？"}}) {
        char16_t wide[40];
        const auto n = core::ToUtf16(text, wide, std::size(wide)).written;
        if (auto *box = reinterpret_cast<NwLytTextBox *>(ask_.Find(name))) CALL(nwlyt_TextBox_SetString)(box, reinterpret_cast<const std::uint16_t *>(wide), 0, unsigned(n));
    }
    // 大きい絵と書き換える絵は、資源の写し（線形ヒープ）を直接貼る。登録した絵は VRAM へ写した物が使われ、書き換えても変わらない。
    if (!lyt::SetTexture(Picture("Town"), Pixels(assets_->town), unsigned(TownSide), unsigned(Format::L8)) ||
        !lyt::SetTexture(Picture("TownN"), Pixels(assets_->town), unsigned(TownSide), unsigned(Format::L8)) ||
!lyt::SetTexture(Picture("Cells"), Pixels(assets_->cells), unsigned(Side), unsigned(Format::A8)) ||
        !lyt::SetTexture(Picture("Brush"), Pixels(assets_->brush), unsigned(layout::Brush), unsigned(Format::Rgba4)))
        return Fail("画面を組み立てられませんでした");
    for (int i = 0; i < layout::Marks; ++i) mark_panes_[i] = Picture("h%02d", i);
    for (int i = 0; i < layout::Lines; ++i) { line_panes_[0][i] = Find("v%d", i); line_panes_[1][i] = Find("w%d", i); }
    built_ = true;
    applied_valid_ = false;
    return PanelBuild::Ready;
}
void Board::Show(bool shown) {
    if (!built_ || shown_ == shown) return;
    frame_ = frame_ && frame_ < Slide ? Slide - frame_ : 0; // 途中で反転したら、進んだ分だけ戻る
    shown_ = shown;
}
void Board::Decided(Part part) {
    if (part == Part::AskNo) asks_[No].Decide();
    if (part == Part::AskYes) asks_[Yes].Decide();
}
void Board::Text(const char *name, const char *text) {
    auto *box = reinterpret_cast<NwLytTextBox *>(main_.Find(name));
    if (!box) return;
    char16_t wide[8];
    const auto n = core::ToUtf16(text, wide, std::size(wide)).written;
    CALL(nwlyt_TextBox_SetString)(box, reinterpret_cast<const std::uint16_t *>(wide), 0, unsigned(n));
}
void Board::Clip(NwLytPicture *p, float x, float y, float w, float h, float u, float v, float du, float dv) {
    const float l = std::max(x, 0.0f), t = std::max(y, 0.0f), r = std::min(x + w, float(layout::MapW)), b = std::min(y + h, float(layout::MapH));
    const bool whole = l == x && t == y && r == x + w && b == y + h, turned = p->pane.rotate[2] != 0;
    const bool shown = r > l && b > t && (whole || !turned); // 回した絵は切れないので、全部入る時だけ出す
    lyt::SetVisible(&p->pane, shown);
    if (!shown) return;
    const float u0 = u + du * (l - x) / w, u1 = u + du * (r - x) / w, v0 = v + dv * (t - y) / h, v1 = v + dv * (b - y) / h;
    const float uv[4][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}};
    lyt::SetUv(p, 0, uv);
    lyt::SetSize(&p->pane, r - l, b - t);
    lyt::SetPosition(&p->pane, float(layout::MapX) + (l + r) / 2 - MapCentreX, MapCentreY - float(layout::MapY) - (t + b) / 2);
}
void Board::Upload() {
    auto *to = Pixels(assets_->cells);
    std::memcpy(to, view_.cells->data(), Bytes);
    CALL(GpuCache_QueueFlushRange)(to, Bytes);
}
// 外側に、白 1 画素と濃い茶色 1 画素の枠。絵の (2, 2) がブラシの左上。
void Board::DrawBrush() {
    constexpr int Size = layout::Brush, Edge = 2;
    constexpr std::uint16_t White = 0xFFFF, Dark = 0x421F;
    static_assert(MaxBrush * 8 + 2 * Edge <= Size);
    std::vector<std::uint8_t> fill(std::size_t(Size * Size)), wide(fill.size());
    const int side = view_.size * view_.pixels;
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x)
        fill[std::size_t((y + Edge) * Size + x + Edge)] = InBrush(view_.size, x / view_.pixels, y / view_.pixels) ? Edge + 1 : 0;
    // 横・縦の順に広げる。値は「中 = 3、1 画素外 = 2、2 画素外 = 1」
    const auto spread = [&](std::vector<std::uint8_t> &to, const std::vector<std::uint8_t> &from, int step) {
        for (int y = 0; y < Size; ++y) for (int x = 0; x < Size; ++x) {
            const int at = y * Size + x, along = step == 1 ? x : y;
            int best = from[std::size_t(at)];
            for (int k = 1; k <= Edge; ++k) for (const int d : {-k, k})
                if (along + d >= 0 && along + d < Size && from[std::size_t(at + d * step)] == Edge + 1) best = std::max(best, Edge + 1 - k);
            to[std::size_t(at)] = std::uint8_t(best);
        }
    };
    spread(wide, fill, 1);
    std::vector<std::uint8_t> out(fill.size());
    for (int y = 0; y < Size; ++y) for (int x = 0; x < Size; ++x) {
        int best = 0;
        for (int d = -Edge; d <= Edge; ++d) if (y + d >= 0 && y + d < Size) if (const int v = wide[std::size_t((y + d) * Size + x)]) best = std::max(best, std::min(v, Edge + 1 - std::abs(d)));
        out[std::size_t(y * Size + x)] = std::uint8_t(best);
    }
    auto *to = Pixels(assets_->brush);
    for (int y = 0; y < Size; ++y) for (int x = 0; x < Size; ++x) {
        const auto v = out[std::size_t(y * Size + x)];
        const std::uint16_t colour = v == Edge ? White : v == Edge - 1 ? Dark : 0;
        std::memcpy(to + 2 * Tiled(x, y, Size), &colour, 2);
    }
    CALL(GpuCache_QueueFlushRange)(to, unsigned(Size * Size * 2));
}
void Board::ApplyMap() {
    using namespace layout;
    const auto &now = view_, &was = applied_;
    const bool all = !applied_valid_, moved = all || now.pixels != was.pixels || now.left != was.left || now.top != was.top;
    if (now.cells && (all || now.revision != was.revision || now.cells != was.cells)) Upload();
    const int px = now.pixels;
    if (moved) {
        const float x = float(now.left), y = float(now.top), w = float(MapW), h = float(MapH);
        const auto window = [&](const char *name, float scale) { // scale: 画面の 1 画素が、絵の幅のいくつ分か
            const float uv[4][2] = {{x * scale, y * scale}, {(x + w) * scale, y * scale}, {x * scale, (y + h) * scale}, {(x + w) * scale, (y + h) * scale}};
            lyt::SetUv(Picture(name), 0, uv);
        };
        for (const char *name : {"Town", "TownN"}) window(name, 4.0f / float(px * 512));
        window("Cells", 1.0f / float(px * Side));
        lyt::SetVisible(Find("Town"), px < 8);
        lyt::SetVisible(Find("TownN"), px >= 8);
        lyt::SetVisible(Find("Grid"), px >= 8);
        if (px >= 8) {
            const float u = float(now.left % 8) / 8, v = float(now.top % 8) / 8;
            const float uv[4][2] = {{u, v}, {u + w / 8, v}, {u, v + h / 8}, {u + w / 8, v + h / 8}};
            lyt::SetUv(Picture("Grid"), 0, uv);
        }
        const int acre = 16 * px; // 区画の境目の線
        const auto lines = [&](generated::NwLytPane *const (&panes)[Lines], int from, int size, bool upright) {
            int at = acre - from % acre;
            for (int i = 0; i < Lines; ++i, at += acre) {
                auto *pane = panes[i];
                lyt::SetVisible(pane, at < size);
                pane->alpha = px >= 8 ? 170 : 110;
                if (upright) lyt::SetPosition(pane, float(MapX + at) + .5f - MapCentreX, 0);
                else lyt::SetPosition(pane, 0, MapCentreY - float(MapY + at) - .5f);
            }
        };
        lines(line_panes_[0], now.left, MapW, true);
        lines(line_panes_[1], now.top, MapH, false);
    }
    const bool other = all || now.mark_count != was.mark_count || now.marks != was.marks;
    if (moved || other || now.show_marks != was.show_marks) {
        for (int i = 0; i < Marks; ++i) {
            auto *picture = mark_panes_[i];
            const bool any = unsigned(i) < now.mark_count;
            const auto &mark = now.marks[std::size_t(i)];
            const auto look = terrain::LookOf(mark.kind);
            if (any && other) {
                lyt::SetTexture(picture, arc_, look.second ? "tc_mpi_B_00.bclim" : "tc_mpi_A_00.bclim");
                picture->pane.rotate[2] = float(look.turn);
            }
            if (!any || !now.show_marks) { lyt::SetVisible(&picture->pane, false); continue; }
            Clip(picture, float(int(mark.x) * px + px / 2 - now.left + look.right - 8), float(int(mark.y) * px + px / 2 - now.top - look.up - 8), 16, 16,
                 float(look.column) / 4, float(look.row) / 4, .25f, .25f);
        }
    }
    if (moved || now.me_x != was.me_x || now.me_y != was.me_y) {
        const auto at = [px](float cell, int from) { return std::floor(cell * float(px)) - float(from) - 8; };
        Clip(Picture("Me"), at(now.me_x, now.left), at(now.me_y, now.top), 16, 16, .5f, .5f, .25f, .25f);
    }
    if (now.brush && (all || now.size != was.size || px != was.pixels || !was.brush)) DrawBrush();
    if (now.brush) {
        const auto at = [&](int centre, int from) { return float(BrushStart(centre, now.size) * px - from - 2); };
        Clip(Picture("Brush"), at(now.at.x, now.left), at(now.at.z, now.top), Brush, Brush, 0, 0, 1, 1);
    } else if (all || was.brush) lyt::SetVisible(Find("Brush"), false);
}
// 濃い茶色のボタン（押されたまま・触れている形は、ゲームの編集画面と同じ）と、キー。
void Board::Press(Part part, bool on) {
    const auto &button = layout::Buttons[unsigned(part)];
    auto *group = main_.Find(button.name);
    const bool key = part == Part::Smaller || part == Part::Larger;
    lyt::SetPosition(group, group->translate[0], rest_[unsigned(part)] - (on ? key ? 1.0f : 2.0f : 0.0f));
    char name[12];
    if (key) {
        std::snprintf(name, sizeof(name), "%sb", button.name);
        lyt::SetTexture(Picture(name), arc_, on ? "KtpQweKey00on.bclim" : "KtpQweKey00.bclim");
        return;
    }
    const Colour low[] = {{55, 0, 35, 0}, {255, 70, 25, 0}}, high[] = {{115, 75, 75, 255}, {255, 150, 55, 255}};
    for (int i = 0; i < 9; ++i) {
        std::snprintf(name, sizeof(name), "%sb%d%d", button.name, i / 3, i % 3);
        Paint(Picture(name), 0, low[on]);
        Paint(Picture(name), 1, high[on]);
    }
}
// ゲームの共通のボタンの色と動き。look: 0 = ふだん（水色）、1 = 選ばれている（橙）、2 = 押せない。
void Board::Common(Part part, unsigned look, bool on) {
    static constexpr struct { Colour low, high, shade, top, bottom; } Looks[] = {
        {{0, 200, 195, 0}, {235, 255, 255, 255}, {215, 255, 255, 255}, {105, 45, 20, 255}, {35, 10, 0, 255}},
        {{255, 165, 40, 0}, {255, 245, 205, 255}, {255, 233, 170, 255}, {198, 95, 0, 255}, {208, 35, 0, 255}},
        {{103, 170, 185, 0}, {103, 170, 185, 255}, {215, 255, 255, 0}, {15, 115, 115, 255}, {15, 115, 115, 255}},
    };
    const char *base = layout::Buttons[unsigned(part)].name;
    auto *group = main_.Find(base);
    lyt::SetPosition(group, group->translate[0], rest_[unsigned(part)] - (on ? 2.0f : 0.0f));
    char name[12];
    for (const bool right : {false, true}) {
        std::snprintf(name, sizeof(name), "%sb%c", base, right ? 'R' : 'L');
        auto *picture = Picture(name);
        Paint(picture, 0, Looks[look].low);
        Paint(picture, 1, Looks[look].high);
        // 押すと、つやの向きが半回転する
        const float from = right ? 80.0f / 128 : 0, to = from + 48.0f / 128, u0 = on ? 1 - from : from, u1 = on ? 1 - to : to, v0 = on ? 1.0f : 0.0f, v1 = 1 - v0;
        const float uv[4][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v1}};
        lyt::SetUv(picture, 0, uv);
    }
    std::snprintf(name, sizeof(name), "%sS", base);
    Paint(main_.Find(name), Looks[look].shade, Looks[look].shade);
    std::snprintf(name, sizeof(name), "%sT", base);
    Paint(main_.Find(name), Looks[look].top, Looks[look].bottom);
}
void Board::ApplyTools() {
    const auto &now = view_, &was = applied_;
    const bool all = !applied_valid_;
    const auto held = [](const View &v, Part part) {
        return v.pressed == part || (part == Part::Grow && !v.erase) || (part == Part::Erase && v.erase) || (part == Part::Marks && v.show_marks);
    };
    for (unsigned i = 0; i < ButtonCount; ++i) {
        const auto part = Part(i);
        if (part == Part::Decide || part == Part::Close) continue;
        if (const bool on = held(now, part); all || on != held(was, part)) Press(part, on);
    }
    const auto look = [](const View &v, Part part) { return part == Part::Decide ? v.decide ? 1u : 2u : v.pressed == part ? 1u : 0u; };
    for (const auto part : {Part::Decide, Part::Close}) {
        const auto on = [&](const View &v) { return v.pressed == part && look(v, part) != 2; };
        if (all || look(now, part) != look(was, part) || on(now) != on(was)) Common(part, look(now, part), on(now));
    }
    char text[16];
    const auto number = [&](const char *name, const char *format, int value, int before) {
        if (!all && value == before) return;
        std::snprintf(text, sizeof(text), format, value);
        Text(name, text);
    };
    number("zmT", "×%d", now.pixels / 2, was.pixels / 2);
    number("szT", "%d", now.size, was.size);
    number("opT", "%d%%", now.opacity, was.opacity);
    using Bar = lyt::ScrollBar::Part;
    scroll_.SetKnob(KnobAt(now.opacity));
    scroll_.SetPressed(now.pressed == Part::Less ? Bar::Up : now.pressed == Part::More ? Bar::Down : now.pressed == Part::Rail ? Bar::Knob : Bar::None);
}
void Board::Animate() {
    ++time_;
    if (frame_ < Slide) ++frame_;
    // 出入り: 地図は左、道具は右、棒は下から滑り込む。
    const float t = float(frame_) / Slide, away = shown_ ? 1 - Ease(t) : t * t;
    const auto slide = [&](const char *name, float x, float y, float dx, float dy) { lyt::SetPosition(Find(name), x - 160.0f + dx * away, 120.0f - y + dy * away); };
    slide("N_Map", MapCentreX, MapCentreY, -245, 0);
    slide("N_Tool", 278.5f, 103, 85, 0);
    slide("N_Foot", 160, 223, 0, -36);
    scroll_.Place(float(layout::BarX) - 160, 120 - float(layout::BarY) - 36 * away);
    Find("Back")->alpha = std::uint8_t(255 * (1 - away));
    // 背景の模様が斜めに流れる。
    const float b = float(time_ % BackFrames) / BackFrames;
    const float back[4][2] = {{-b, -b}, {6.75f - b, -b}, {-b, 3.75f - b}, {6.75f - b, 3.75f - b}};
    lyt::SetUv(Picture("Back"), 0, back);
    for (unsigned i = 0; i < Asks; ++i) {
        asks_[i].Show(shown_ && view_.ask);
        asks_[i].SetPressed(view_.pressed == (i == No ? Part::AskNo : Part::AskYes));
        asks_[i].Step();
    }
}
void Board::Update() {
    if (!built_) return;
    ApplyMap();
    ApplyTools();
    applied_ = view_;
    applied_valid_ = true;
    Animate();
}
void Board::Draw() {
    if (!built_) return;
    main_.Commit(1);
    scroll_.Commit();
    if (applied_.ask) ask_.Commit(1);
    else ask_.Detach();
    for (auto &b : asks_) {
        if (applied_.ask) b.Commit();
        else b.Detach();
    }
}
void Board::Detach() {
    main_.Detach();
    scroll_.Detach();
    ask_.Detach();
    for (auto &b : asks_) b.Detach();
}
void Board::Reset() {
    main_.Reset();
    scroll_.Reset();
    ask_.Reset();
    for (auto &b : asks_) b.Reset();
    arc_.Reset();
    button_arc_.Reset();
    scroll_arc_.Reset();
    assets_.reset();
    view_ = applied_ = {};
    built_ = shown_ = applied_valid_ = false;
    frame_ = 0;
}
#undef CALL
} // namespace gohan::game::grass
#endif
