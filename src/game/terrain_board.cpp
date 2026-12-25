#include "game/terrain_board.hpp"
#include "terrain_layout.hpp"
#include <cstdio>

namespace gohan::game::terrain {
namespace {
using Button = lyt::CommonButton;
static_assert(layout::Houses == int(MaxMarks));
constexpr int FootTop = 207, FootBottom = 239;
constexpr int AskLeft = 97, AskRight = 223, AskMiddle = 145; // 確認の窓のボタンの中心
bool Inside(int x, int y, int left, int top, int width, int height) { return x >= left && x < left + width && y >= top && y < top + height; }
} // namespace
float BarHeight(int y) { return float(layout::BarY - y); }
Target HitTest(int x, int y, bool ask) {
    using namespace layout;
    if (ask) {
        if (Inside(x, y, AskLeft - Button::Width / 2, AskMiddle - Button::Height / 2, Button::Width, Button::Height)) return {Target::AskCancel, 0};
        if (Inside(x, y, AskRight - Button::Width / 2, AskMiddle - Button::Height / 2, Button::Width, Button::Height)) return {Target::AskDecide, 0};
        return {};
    }
    if (y < TabH + 2) {
        const int i = (x - TabX) / TabDx;
        return x >= TabX && i < int(Tab::Count) && x - TabX - i * TabDx < TabW ? Target{Target::Tab, i} : Target{};
    }
    if (Inside(x, y, MapX, MapY, Cell * int(Width), Cell * int(Height))) return {Target::Cell, (x - MapX) / Cell + int(Width) * ((y - MapY) / Cell)};
    if (Inside(x, y, ListX - 2, ListY - 3, ListDx * 2, ListDy * 4)) return {Target::Choice, (x - ListX + 2) / ListDx + 2 * ((y - ListY + 3) / ListDy)};
    using Knob = lyt::ScrollKnob;
    constexpr int BarLeft = BarX - Knob::TouchWidth / 2;
    if (Inside(x, y, BarLeft, BarY - Knob::Arrow - Knob::ArrowHeight / 2, Knob::TouchWidth, Knob::ArrowHeight)) return {Target::Up, 0};
    if (Inside(x, y, BarLeft, BarY + Knob::Arrow - Knob::ArrowHeight / 2, Knob::TouchWidth, Knob::ArrowHeight)) return {Target::Down, 0};
    if (Inside(x, y, BarLeft, BarY - Knob::TrackHeight / 2, Knob::TouchWidth, Knob::TrackHeight)) return {Target::Rail, 0};
    if (y >= FootTop && y < FootBottom) {
        if (x < 120) return {Target::Cancel, 0};
        if (x >= 200) return {Target::Decide, 0};
    }
    return {};
}
} // namespace gohan::game::terrain

#ifdef GOHAN_DEV
#include "core/utf.hpp"
#include "game/heap.hpp"
#include <cmath>
#include <cstring>

namespace gohan::game::terrain {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr unsigned MainCommands = 0x18000, AskCommands = 0x4000, PartCommands = 4 * 0x1400 + 0x2000, CommandSpare = 0x8000, ResourceSpare = 0x10000;
constexpr std::uint8_t Priority = 0xFF;
constexpr unsigned StripeFrames = 40, BackFrames = 125, PulseFrames = 48; // 縞・背景の 1 周はゲームと同じ
constexpr float Pi = 3.14159265f;
using Colour = std::uint8_t[4];

void SetUv(NwLytPicture *p, unsigned set, const float (&uv)[4][2]) {
    if (!p || !p->tex_coords || set >= p->tex_coord_count) return;
    std::memcpy(p->tex_coords[set].coordinates, uv, sizeof(uv));
    p->uv_calculated = 0;
}
void Paint(NwLytPicture *p, unsigned index, const Colour &c) {
    if (!p || !p->material) return;
    auto *at = reinterpret_cast<std::uint8_t *>(p->material->colors) + 4 * index;
    if (!std::memcmp(at, c, 4)) return;
    std::memcpy(at, c, 4);
    p->material->flags &= ~4u;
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
    if (!button_arc_.LoadStep(Button::ArcPath) || !scroll_arc_.LoadStep(lyt::ScrollBar::ArcPath)) return PanelBuild::Pending;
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
    for (const char *name : {"N_Map", "N_List", "N_Tabs", "N_Foot", "Back", "RingM", "RingL", "CapF", "Hand"})
        if (!main_.Find(name)) return Fail("画面を組み立てられませんでした");
    constexpr float Middle = 120.0f - float(AskMiddle);
    if (!buttons_[No].Build(button_arc_, "やめる", Button::Left, Button::Bottom, false, Priority) || !buttons_[Ok].Build(button_arc_, "けってい", Button::Right, Button::Bottom, true, Priority) ||
        !buttons_[AskNo].Build(button_arc_, "やめる", float(AskLeft) - 160, Middle, false, Priority) || !buttons_[AskOk].Build(button_arc_, "はい", float(AskRight) - 160, Middle, true, Priority))
        return Fail("ボタンを組み立てられませんでした");
    if (!scroll_.Build(scroll_arc_, Priority)) return Fail("スクロールバーを組み立てられませんでした");
    built_ = true;
    applied_valid_ = false;
    return PanelBuild::Ready;
}
void Board::Show(bool shown) {
    if (!built_ || shown_ == shown) return;
    frame_ = frame_ && frame_ < Slide ? Slide - frame_ : 0; // 途中で反転したら、進んだ分だけ戻る
    shown_ = shown;
    for (const auto id : {No, Ok}) buttons_[id].Show(shown);
}
void Board::Decided(Target target) {
    constexpr Target::Kind Kinds[] = {Target::Cancel, Target::Decide, Target::AskCancel, Target::AskDecide};
    for (unsigned i = 0; i < Buttons; ++i) if (target.kind == Kinds[i]) buttons_[i].Decide();
}
void Board::Place(const char *format, int index, float x, float y, float w, float h) {
    auto *p = Find(format, index);
    if (!p || !p->parent) return;
    // 組の中心は、出入りで動く前の場所（レイアウトの値）で数える。地図の組は (105, 115)、一覧は (264, 115)。
    const bool list = p->parent == Find("N_List");
    lyt::SetPosition(p, x + w / 2 - (list ? 264.0f : 105.0f), 115.0f - (y + h / 2));
}
bool Board::Arrow(const char *format, int index, int number, float x, float y, float acre) {
    for (const auto &arrow : layout::Arrows) {
        if (arrow.number != number) continue;
        char name[20];
        std::snprintf(name, sizeof(name), "own_flow%u.bclim", unsigned(arrow.shape));
        lyt::SetTexture(Picture(format, index), arc_, name);
        // 1 画素の線がにじまないように、画素の境目に合わせる。絵の中の矢印の中心は (7.5, 7.5)。
        const auto snap = [](float v) { return std::floor(v + .5f); };
        Place(format, index, snap(x + float(arrow.x) * acre / 128 - 7.5f), snap(y + float(arrow.y) * acre / 128 - 7.5f), layout::Flow, layout::Flow);
        return true;
    }
    return false;
}
void Board::Text(const char *name, const char *text, bool ask) {
    auto *box = reinterpret_cast<NwLytTextBox *>(ask ? ask_.Find(name) : main_.Find(name));
    if (!box) return;
    char16_t wide[40];
    const auto n = core::ToUtf16(text, wide, std::size(wide)).written;
    CALL(nwlyt_TextBox_SetString)(box, reinterpret_cast<const std::uint16_t *>(wide), 0, unsigned(n));
}
// 前と違う所だけを書く。
void Board::Apply() {
    using namespace layout;
    const auto &now = view_, &was = applied_;
    const bool all = !applied_valid_;
    char name[16];
    for (int i = 0; i < int(Cells); ++i)
        if (all || now.map[i] != was.map[i]) lyt::SetTexture(Picture("m%02d", i), arc_, PictureOf(*assets_, now.map[i]).c_str());
    if (all || now.map != was.map) {
        int used = 0;
        for (int i = 0; i < int(Cells) && used < Flows; ++i)
            if (Arrow("f%02d", used, now.map[i], float(MapX + i % int(Width) * Cell), float(MapY + i / int(Width) * Cell), Acre)) lyt::SetVisible(Find("f%02d", used++), true);
        for (; used < Flows; ++used) lyt::SetVisible(Find("f%02d", used), false);
    }
    if (all || now.marks != was.marks || now.mark_count != was.mark_count) {
        for (int i = 0; i < Houses; ++i) {
            auto *picture = Picture("h%02d", i);
            const bool shown = unsigned(i) < now.mark_count;
            lyt::SetVisible(&picture->pane, shown);
            if (!shown) continue;
            const auto &mark = now.marks[std::size_t(i)];
            const auto look = LookOf(mark.kind);
            lyt::SetTexture(picture, arc_, look.second ? "tc_mpi_B_00.bclim" : "tc_mpi_A_00.bclim");
            const float u = float(look.column) / 4, v = float(look.row) / 4, uv[4][2] = {{u, v}, {u + .25f, v}, {u, v + .25f}, {u + .25f, v + .25f}};
            SetUv(picture, 0, uv);
            picture->pane.rotate[2] = float(look.turn);
            // ゲームと同じく、マスの位置を画素に丸めてから、種類ごとのずれを足す。
            const auto at = [](std::uint8_t tile) { return float((int(tile) * Cell * 2 + int(TilesPerAcre)) / (int(TilesPerAcre) * 2)); };
            Place("h%02d", i, float(MapX) + at(mark.x) + float(look.right) - 8, float(MapY) + at(mark.y) - float(look.up) - 8, 16, 16);
        }
    }
    if (all || now.changed != was.changed) {
        int leaf = 0;
        for (int i = 0; i < int(Cells); ++i) {
            const float x = float(MapX + i % int(Width) * Cell), y = float(MapY + i / int(Width) * Cell);
            if (now.changed >> i & 1 && leaf < Leaves) {
                Place("k%02d", leaf, x + 12, y - 1, 16, 16);
                Place("l%02d", leaf, x + 13.5f, y + .5f, 13, 13);
                lyt::SetVisible(Find("k%02d", leaf), true);
                lyt::SetVisible(Find("l%02d", leaf++), true);
            }
        }
        for (; leaf < Leaves; ++leaf) {
            lyt::SetVisible(Find("k%02d", leaf), false);
            lyt::SetVisible(Find("l%02d", leaf), false);
        }
    }
    if (all || now.cell != was.cell) {
        lyt::SetVisible(Find("RingM"), now.cell >= 0);
        if (now.cell >= 0) Place("RingM", 0, float(MapX + now.cell % int(Width) * Cell), float(MapY + now.cell / int(Width) * Cell), Acre, Acre);
    }
    for (int i = 0; i < int(View::Shown); ++i) {
        const auto &item = now.items[i];
        if (!all && item == was.items[i]) continue;
        auto *picture = Picture("c%d", i);
        const bool shown = item.number >= 0;
        lyt::SetVisible(&picture->pane, shown);
        lyt::SetVisible(Find("b%d", i), shown);
        lyt::SetVisible(Find("g%d", i), Arrow("g%d", i, item.number, float(ListX + i % 2 * ListDx), float(ListY + i / 2 * ListDy), ListPic));
        if (!shown) continue;
        lyt::SetTexture(picture, arc_, PictureOf(*assets_, std::uint16_t(item.number)).c_str());
    }
    if (all || now.chosen != was.chosen) {
        const bool shown = now.chosen >= 0 && now.chosen < int(View::Shown);
        lyt::SetVisible(Find("RingL"), shown);
        if (shown) Place("RingL", 0, float(ListX + now.chosen % 2 * ListDx), float(ListY + now.chosen / 2 * ListDy), ListPic, ListPic);
    }
    scroll_.Set(now.knob, now.row);
    const auto pressed_tab = [](const View &v) { return v.pressed.kind == Target::Tab ? v.pressed.index : -1; };
    if (all || now.tab != was.tab || pressed_tab(now) != pressed_tab(was)) {
        // 選んだタブだけ、明るい地と縞・白いふち・濃い文字。押している間は、色はそのままで 2 画素下がる。
        constexpr std::uint32_t Dark[] = {0xFF223AA8, 0xFF9C5F13, 0xFF666A0B, 0xFF187A3D, 0xFF0A5796}, White = 0xFFFFFFFF, Glow = 0xFFF0FDFF;
        constexpr std::uint32_t Edge[] = {0xFF344AB0, 0xFFA86F1F, 0xFF787A12, 0xFF28844A, 0xFF1A69A8};
        for (int i = 0; i < int(Tab::Count); ++i) {
            const bool on = i == int(now.tab);
            auto *group = Find("tb%d", i);
            lyt::SetPosition(group, group->translate[0], i == pressed_tab(now) ? -2.0f : 0.0f);
            lyt::SetVisible(Find("w%d", i), on);
            lyt::SetVisible(Find("s%d", i), on);
            lyt::SetVisible(Find("t%d", i), !on);
            const auto colour = [&](const char *format, std::uint32_t c) {
                auto *box = reinterpret_cast<NwLytTextBox *>(Find(format, i));
                std::memcpy(&box->top_color, &c, 4);
                std::memcpy(&box->bottom_color, &c, 4);
                box->dirty |= 1;
            };
            colour("x%d", on ? Dark[i] : White);
            colour("y%d", on ? Glow : Edge[i]);
        }
    }
    if (all || now.percent != was.percent) {
        std::snprintf(name, sizeof(name), "容量 %u%%", now.percent);
        Text("CapT", name);
        const float width = float(CapW) * std::min(now.percent, 100u) / 100.0f;
        auto *bar = Picture("CapF");
        lyt::SetSize(&bar->pane, width, CapH);
        lyt::SetPosition(&bar->pane, float(CapX) + width / 2 - 160.0f, bar->pane.translate[1]);
        const Colour fine{255, 160, 30, 255}, over{226, 52, 40, 255};
        Paint(bar, 1, now.percent > 100 ? over : fine);
    }
    buttons_[Ok].SetEnabled(now.decide);
    if (now.ask[0] && (all || now.ask[0] != was.ask[0])) {
        Text("Line0", now.ask[0], true);
        Text("Line1", now.ask[1] ? now.ask[1] : "", true);
        buttons_[AskOk].SetText(now.yes);
    }
    applied_ = now;
    applied_valid_ = true;
}
void Board::Animate() {
    using namespace layout;
    ++time_;
    if (frame_ < Slide) ++frame_;
    // 出入り: 地図は左、一覧は右、タブは上、ボタンは下から滑り込む。
    const float t = float(frame_) / Slide, away = shown_ ? 1 - Ease(t) : t * t;
    const auto slide = [&](const char *name, float x, float y, float dx, float dy) { lyt::SetPosition(Find(name), x - 160.0f + dx * away, 120.0f - y + dy * away); };
    slide("N_Map", 105, 115, -215, 0);
    slide("N_List", 264, 115, 115, 0);
    scroll_.Place(float(BarX) - 160 + 115 * away, 120 - float(BarY));
    using Part = lyt::ScrollBar::Part;
    const auto held = applied_.pressed.kind;
    scroll_.SetPressed(held == Target::Up ? Part::Up : held == Target::Down ? Part::Down : held == Target::Rail ? Part::Knob : Part::None);
    slide("N_Tabs", 160, 0, 0, 30);
    slide("N_Foot", 160, 223, 0, -38);
    Find("Back")->alpha = std::uint8_t(255 * (1 - away));
    // 背景の模様が斜めに流れる。
    const float b = float(time_ % BackFrames) / BackFrames;
    const float back[4][2] = {{-b, -b}, {6.75f - b, -b}, {-b, 3.75f - b}, {6.75f - b, 3.75f - b}};
    SetUv(Picture("Back"), 0, back);
    // 選んだタブの縞: 8×8 の素材を 45 度・4 倍で敷き、40 フレームで 1 周。
    {
        const float go = float(time_ % StripeFrames) / StripeFrames, c = std::cos(Pi / 4) * 4, w = float(TabW) / 32, h = float(TabH + 2) / 32;
        const float corner[4][2] = {{0, 0}, {w, 0}, {0, h}, {w, h}};
        float uv[4][2];
        for (unsigned i = 0; i < 4; ++i) {
            const float u = corner[i][0] - .5f, v = corner[i][1] - .5f;
            uv[i][0] = (u - v) * c + .5f - go;
            uv[i][1] = (u + v) * c + .5f - go;
        }
        SetUv(Picture("s%d", int(applied_.tab)), 1, uv);
    }
    // 選んだ枠はゆっくり光る。
    const auto glow = std::uint8_t(205 + 50 * std::cos(2 * Pi * float(time_ % PulseFrames) / PulseFrames));
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) for (const char *ring : {"RingM", "RingL"}) {
        char name[12];
        std::snprintf(name, sizeof(name), "%s%d%d", ring, j, i);
        if (auto *p = main_.Find(name)) p->alpha = glow;
    }
    // ボタンの動きは、ゲームの部品に任せる。
    constexpr Target::Kind Kinds[] = {Target::Cancel, Target::Decide, Target::AskCancel, Target::AskDecide};
    for (unsigned i = 0; i < Buttons; ++i) {
        if (i >= AskNo) buttons_[i].Show(shown_ && applied_.ask[0]);
        buttons_[i].SetPressed(applied_.pressed.kind == Kinds[i]);
        buttons_[i].Step();
    }
    // 手のカーソル
    auto *hand = Find("Hand");
    lyt::SetVisible(hand, applied_.hand && applied_.cell >= 0 && !applied_.ask[0] && Live());
    if (applied_.cell >= 0) {
        const float swing = 1.5f * std::sin(2 * Pi * float(time_ % PulseFrames) / PulseFrames);
        lyt::SetPosition(hand, float(MapX + applied_.cell % int(Width) * Cell) + 32 - 160 + swing, 120 - float(MapY + applied_.cell / int(Width) * Cell) - 32 - swing);
    }
}
void Board::Update() {
    if (!built_) return;
    Apply();
    Animate();
}
void Board::Draw() {
    if (!built_) return;
    main_.Commit(1);
    scroll_.Commit();
    for (const auto id : {No, Ok}) buttons_[id].Commit();
    if (applied_.ask[0]) ask_.Commit(1);
    else ask_.Detach();
    for (const auto id : {AskNo, AskOk}) {
        if (applied_.ask[0]) buttons_[id].Commit();
        else buttons_[id].Detach();
    }
}
void Board::Detach() {
    main_.Detach();
    scroll_.Detach();
    ask_.Detach();
    for (auto &b : buttons_) b.Detach();
}
void Board::Reset() {
    main_.Reset();
    scroll_.Reset();
    ask_.Reset();
    for (auto &b : buttons_) b.Reset();
    arc_.Reset();
    button_arc_.Reset();
    scroll_arc_.Reset();
    assets_.reset();
    built_ = shown_ = applied_valid_ = false;
    frame_ = 0;
}
#undef CALL
} // namespace gohan::game::terrain
#endif
