// 候補欄の描画の指示（ui/candidate_bar）。文字は必ずゲームの書体で、欄の中だけに描く。
#include "ui/candidate_bar.hpp"
#include "font_fixture.hpp"
#include "game/lyt/renderer.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>

// 描画の部品を丸ごとリンクするので、ゲーム側の関数を空で用意する（ここでは呼ばれない）。
namespace gohan::game::lyt {
RendererMemory ReadRendererMemory() { return {}; }
InstallResult InstallRenderer(const FontResource &, BackgroundAllocation *) { return InstallResult::MissingBindings; }
bool Present(const Drawing &) { return false; }
bool DetachRenderer() { return true; }
void WaitMilliseconds(unsigned) {}
} // namespace gohan::game::lyt

namespace bar = gohan::ui::candidate_bar;
namespace renderer = gohan::ui::renderer;
using gohan::game::lyt::Kind;
int main() {
    auto canvas = std::make_unique<renderer::BottomCanvas>();
    const auto draw = [&](const bar::View &view) {
        bar::Show(view);
        canvas->Begin(renderer::Screen::Bottom);
        bar::Draw(*canvas);
        return canvas->View();
    };
    bar::View view;
    view.busy = true;
    assert(!bar::Visible() && draw(view).Count() == 0 && bar::Visible()); // 書体が無い間は文字を出さない（別の書体で代えない）
    font_fixture::Font font;
    gohan::game::SetLoadedUiFontForHost(&font.res);
    assert(std::fabs(bar::TextWidth(u"あい") - 31 * 0.72f) < 1e-3f);
    assert(bar::Drawable(u"漢字あ") && !bar::Drawable(u"漢語") && !bar::Drawable(u"") && !bar::Drawable(u"A\n"));
    {
        const auto drawn = draw(view); // 「変換中」
        assert(drawn.Count() == 1 && drawn.commands[0].font == renderer::Font::Game && drawn.commands[0].scale == 288);
        assert(drawn.commands[0].bounds.x == 6 && drawn.commands[0].bounds.y == 50);
    }
    // 55 字の候補は、見えている字だけを枠ごとに分ける。
    const std::u16string longest(55, u'A');
    // 左の候補は「い」だけが欄に掛かる。
    const bar::Cell cells[] = {{-20, 40, u"あい", 1}, {12, 55 * 9 * 0.72f + 8, longest, 0}};
    view = {};
    view.cells = cells;
    view.shift = 20;
    view.more_left = view.more_right = true;
    const auto drawn = draw(view);
    unsigned texts = 0, characters = 0, rectangles = 0;
    int next = 0;
    for (std::size_t i = 0; i < drawn.Count(); ++i) {
        const auto &c = drawn.commands[i];
        assert(c.clip.x == 2 && c.clip.width == 276 && c.clip.y == 70 && c.clip.height == 17);
        if (c.kind != Kind::Text) { ++rectangles; continue; }
        assert(c.font == renderer::Font::Game && c.bounds.y == 70);
        ++texts; characters += c.length;
        if (texts > 1) assert(std::abs(c.bounds.x - next) <= 1); // 分けた所で字の間が空かない
        next = c.bounds.x + c.bounds.width;
        if (texts == 1) next = 16;
    }
    assert(rectangles == 3 && characters >= 40 && characters < 56);
    // 背面を伸ばせていない時だけ、地と縁を描く。
    view = {};
    view.panel = true;
    const auto panel = draw(view);
    assert(panel.Count() == 5 && panel.commands[0].bounds.width == 318 && panel.commands[0].color == 0xFF522810u);
    bar::Hide();
    assert(!bar::Visible());
    gohan::game::SetLoadedUiFontForHost(nullptr);
    std::puts("candidate bar: OK");
}
