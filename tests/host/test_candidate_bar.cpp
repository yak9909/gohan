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
// 自前のキーの指示の数: 右上の地 1、キー 3、角の画素 26。文字は 3。
constexpr std::size_t KeyRects = 30, KeyTexts = 3;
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
    assert(!bar::Visible() && draw(view).Count() == KeyRects && bar::Visible()); // 書体が無い間は文字を出さない（別の書体で代えない）
    font_fixture::Font font;
    gohan::game::SetLoadedUiFontForHost(&font.res);
    assert(std::fabs(bar::TextWidth(u"あい") - 31 * 0.72f) < 1e-3f);
    assert(bar::Drawable(u"漢字あ") && !bar::Drawable(u"漢語") && !bar::Drawable(u"") && !bar::Drawable(u"A\n"));
    {
        const auto drawn = draw(view); // 「変換中」
        assert(drawn.Count() == 1 + KeyRects + KeyTexts && drawn.commands[0].font == renderer::Font::Game && drawn.commands[0].scale == 288);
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
    for (std::size_t i = 0; i < drawn.Count() - KeyRects - KeyTexts; ++i) {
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
    assert(panel.Count() == 5 + KeyRects + KeyTexts && panel.commands[0].bounds.width == 318 && panel.commands[0].color == 0xFF522810u);
    // キーの絵は、写し終えてから使う。押したキーは絵と色が替わり、文字が右下へ 1 画素動く。
    const auto find = [](gohan::game::lyt::ScreenView v, Kind kind, int x) {
        for (std::size_t i = 0; i < v.Count(); ++i)
            if (v.commands[i].kind == kind && v.commands[i].bounds.x >= x) return v.commands[i];
        assert(false);
        return v.commands[0];
    };
    view = {};
    view.shift = 5;
    view.pictures = true;
    const auto normal = draw(view);
    const auto key = find(normal, Kind::Key, 299), arrow = find(normal, Kind::Text, 299);
    assert(key.bounds.y == 7 && key.scale == 0 && key.color == 0xFFD28A46u);
    assert(std::uint16_t(key.source.x) == 0x5F2D && std::uint16_t(key.source.y) == 0xFF96);
    view.pressed = bar::Key::Right;
    const auto pressed = draw(view);
    assert(find(pressed, Kind::Key, 299).scale == 1 && find(pressed, Kind::Text, 299).bounds.y == arrow.bounds.y + 1);
    // 全体が選択中は「解除」。
    const auto letters = [](gohan::game::lyt::ScreenView v) {
        for (std::size_t i = 0; i < v.Count(); ++i)
            if (v.commands[i].kind == Kind::Text && v.commands[i].bounds.y > 40) return unsigned(v.commands[i].length);
        return 0u;
    };
    view.all_selected = true;
    assert(letters(pressed) == 3 && letters(draw(view)) == 2);
    bar::Hide();
    assert(!bar::Visible());
    gohan::game::SetLoadedUiFontForHost(nullptr);
    std::puts("candidate bar: OK");
}
