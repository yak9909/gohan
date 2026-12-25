#include "game/turn_panel.hpp"
#ifdef GOHAN_DEV
#include "core/utf.hpp"
#include "game/heap.hpp"
#include "game/lyt/tab_look.hpp"
#include "game/lyt/top_overlay.hpp"
#include "game/romfs_pictures.hpp"
#include "game/turn_panel_text.hpp"
#include "turn_layout.hpp"
#include <cstdio>

namespace gohan::game::turn_panel {
namespace {
using namespace generated;
constexpr unsigned TabCommands = 0x3000, TextCommands = 0x10000, CommandSpare = 0x8000, ResourceSpare = 0x1000;
constexpr std::uint8_t Priority = 0xFF, TopPriority = 0xFE;
constexpr unsigned Slide = 8, DimFrames = 5, RetireFrames = 4; // 出入り / 暗幕が濃くなるまで / 出すのをやめてから返すまで
constexpr int Colour = 1;
enum class Stage { Idle, Shown, Leaving, Retiring, Failed };
Stage stage = Stage::Idle;
std::vector<std::uint8_t> pictures;
lyt::Arc arc;
lyt::ArcLayout tab, words;
View drawn;
bool painted = false;
unsigned slide = 0, dim = 0, retire = 0, time = 0;

void Free() {
    tab.Reset();
    words.Reset();
    arc.Reset();
}
bool Build() {
    const auto bytes = std::uint32_t(pictures.size()) + ResourceSpare;
    if (pictures.empty() || !heap::LayoutReserveLeft() || !heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, bytes) ||
        !heap::Measure(heap::Kind::Command, 0x80).Allows(TabCommands + TextCommands + CommandSpare, TextCommands)) return false;
    return arc.Copy(pictures.data(), pictures.size()) &&
           tab.BuildData(arc, {std::begin(turn_layout::TabData), std::end(turn_layout::TabData)}, TabCommands, Priority) &&
           words.BuildData(arc, {std::begin(turn_layout::TextData), std::end(turn_layout::TextData)}, TextCommands, TopPriority) &&
           tab.Find("Dim") && tab.Find("N_Tabs") && words.Find("N0") && words.Find("N1") && heap::LayoutReserveLeft();
}
void Write(const char *text) {
    char16_t wide[96]{};
    const auto length = text ? core::ToUtf16(text, wide, std::size(wide)).written : 0;
    const auto rows = SplitRows({wide, length});
    for (int line = 0; line < turn_layout::Lines; ++line) {
        char name[8];
        std::snprintf(name, sizeof(name), "N%d", line);
        const auto row = rows[std::size_t(line)].substr(0, turn_layout::TextRoom - 1);
        const char16_t *start = row.empty() ? u"" : row.data();
        lyt::SetVisible(words.Find(name), !row.empty());
        for (int i = 0; i <= turn_layout::Rims; ++i) {
            if (i < turn_layout::Rims) std::snprintf(name, sizeof(name), "r%d%d", line, i);
            else std::snprintf(name, sizeof(name), "t%d", line);
            if (auto *box = words.Find(name))
                reinterpret_cast<nwlyt_TextBox_SetString_t>(nwlyt_TextBox_SetString_addr)(reinterpret_cast<NwLytTextBox *>(box), reinterpret_cast<const std::uint16_t *>(start), 0, unsigned(row.size()));
        }
    }
}
void Draw(const View &view) {
    ++time;
    if (!painted || view.on != drawn.on || view.pressed != drawn.pressed) lyt::ShowTab(tab, 0, Colour, view.on, view.pressed);
    if (!painted || view.text != drawn.text) Write(view.text);
    drawn = view;
    painted = true;
    if (view.on) lyt::FlowTab(tab, 0, time, float(turn_layout::TabW), float(turn_layout::TabH + 2));
    dim = view.on ? std::min(dim + 1, DimFrames) : dim ? dim - 1 : 0;
    tab.Find("Dim")->alpha = std::uint8_t(turn_layout::DimAlpha * int(dim) / int(DimFrames));
    slide = stage == Stage::Shown ? std::min(slide + 1, Slide) : slide ? slide - 1 : 0;
    const float away = 1 - float(slide) / Slide;
    lyt::SetPosition(tab.Find("N_Tabs"), 0, 120 + 30 * away * away); // 上から滑り込む
    tab.Commit(1);
    if (!view.text) { words.Detach(); return; }
    if (!words.CommitTo(lyt::TopOverlay())) words.Commit(0); // 見本の 3D より手前に出す
}
} // namespace

std::vector<std::uint8_t> LoadPictures() {
    romfs::Session session;
    darc::Writer out;
    constexpr std::uint32_t Limit = 0x8000;
    for (const auto &image : turn_layout::Images) out.Add(image.name, {image.data, image.data + image.bytes});
    if (!romfs::TakePictures(session, "Layout/Menu/menu_tab.arc", {"my_men_tab_00.bclim"}, Limit, out) ||
        !romfs::TakePictures(session, "Layout/chip/chip.arc", {"my_cmn_BaseStripeL8_01.bclim"}, Limit, out)) return {};
    return out.Build();
}
void SetPictures(std::vector<std::uint8_t> next) { pictures = std::move(next); }
bool HitTab(int x, int y) { return x >= turn_layout::TabX && x < turn_layout::TabX + turn_layout::TabW && y >= 0 && y < turn_layout::TabH + 2; }
void Step(bool live, const View &view) {
    switch (stage) {
    case Stage::Idle:
        if (!live) return;
        painted = false;
        slide = dim = 0;
        if (!Build()) { // 出せなくても、カタログはそのまま使える
            Free();
            stage = Stage::Failed;
            return;
        }
        stage = Stage::Shown;
        break;
    case Stage::Shown:
        if (!live) stage = Stage::Leaving;
        break;
    case Stage::Leaving:
        if (live) stage = Stage::Shown;
        else if (!slide && !dim) {
            tab.Detach();
            words.Detach();
            retire = RetireFrames;
            stage = Stage::Retiring;
            return;
        }
        break;
    case Stage::Retiring:
        if (--retire) return;
        Free();
        stage = Stage::Idle;
        return;
    case Stage::Failed:
        if (!live) stage = Stage::Idle;
        return;
    }
    Draw(stage == Stage::Shown ? view : View{});
}
bool Ready() { return stage == Stage::Shown; }
bool Idle() { return stage == Stage::Idle || stage == Stage::Failed; }
void Shutdown() {
    tab.Detach();
    words.Detach();
    stage = Stage::Failed; // 持っている物は残す。終わる時は、ゲームの置き場ごと消える
}
} // namespace gohan::game::turn_panel
#endif
