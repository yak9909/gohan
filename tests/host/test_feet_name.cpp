#include "features/feet_name/tracker.hpp"
#include "features/feet_name/feet_name.hpp"
#include "core/frame.hpp"
#include "game/item_names.hpp"
#include "ui/feet_label.hpp"
#include "features/menu_screen/canvas_surface.hpp"
#include "menu/notices.hpp"
#include "menu/timing.hpp"
#include "font_fixture.hpp"
#include "game/lyt/renderer.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>

namespace gohan::game::lyt {
RendererMemory ReadRendererMemory() { return {}; }
InstallResult InstallRenderer(const FontResource &, BackgroundAllocation *) { return InstallResult::MissingBindings; }
bool Present(const Drawing &) { return false; }
bool DetachRenderer() { return true; }
void WaitMilliseconds(unsigned) {}
}

namespace {
unsigned game_reads = 0, game_names = 0;
bool game_available = true;
std::uint32_t game_item = 0x2001;
}
namespace gohan::game::feet_item {
bool Read(std::uint32_t &value) {
    ++game_reads;
    if (!game_available) return false;
    value = game_item;
    return true;
}
}
namespace gohan::core::files {
AsyncLoad::~AsyncLoad() = default;
AsyncLoad::State AsyncLoad::GetState() const { return State::Empty; }
}
namespace gohan::game::items {
Names &SharedNames() { static Names names; return names; }
bool Names::NameUtf8(std::uint16_t id, char *out, std::size_t capacity) {
    ++game_names;
    std::snprintf(out, capacity, "%s", id == 0x2001 ? "あい" : "漢字");
    return true;
}
}
namespace label = gohan::ui::feet_label;
namespace renderer = gohan::ui::renderer;
using gohan::game::lyt::Kind;

int main() {
    // 足元の値に追従し、無い時は前の名前を残さない。名前表が済むまで番号で示す。
    gohan::features::feet_name::Tracker tracker;
    bool loaded = false;
    unsigned lookups = 0, updates = 0;
    std::string shown;
    const auto lookup = [&](std::uint16_t id, char *out, std::size_t size) {
        ++lookups;
        if (!loaded || id != 0x2001) return false;
        std::snprintf(out, size, "%s", "あい");
        return true;
    };
    std::uint16_t shown_id = 0, shown_flags = 0;
    const auto publish = [&](bool visible, std::uint16_t id, std::uint16_t flags, std::string_view name) {
        ++updates;
        shown = name;
        shown_id = id;
        shown_flags = flags;
        label::Set(visible, id, flags, name);
    };
    const auto step = [&](bool available, std::uint32_t value, bool settled) {
        tracker.Step(available, value, settled, lookup, publish);
    };
    assert(!label::Visible());
    step(false, 0, false);
    step(true, 0x7FFE, false);
    step(true, 0xFFFFFFFF, false);
    assert(updates == 0 && lookups == 0 && !label::Visible());
    step(true, 0x2001, false);
    assert(shown.empty() && shown_id == 0x2001 && shown_flags == 0 && lookups == 1 && label::Visible());
    for (unsigned i = 0; i < 14; ++i) step(true, 0x2001, false);
    assert(lookups == 1);
    loaded = true;
    step(true, 0x2001, false);
    assert(shown == "あい" && lookups == 2);
    step(true, 0x2001, true);
    const auto rev = label::Revision();
    for (unsigned i = 0; i < 30; ++i) step(true, 0x2001, true);
    assert(lookups == 3 && rev == label::Revision());
    step(true, 0x80002001, true);
    assert(shown == "あい" && shown_id == 0x2001 && shown_flags == 0x8000 && label::Revision() != rev);
    const auto buried_revision = label::Revision();
    step(true, 0xFFFF2001, true);
    assert(shown == "あい" && shown_id == 0x2001 && shown_flags == 0xFFFF && label::Revision() != buried_revision);
    step(true, 0x2002, true);
    assert(shown == "不明" && shown_id == 0x2002 && shown_flags == 0);
    step(true, 0x7FFE, true);
    assert(shown.empty() && !label::Visible());
    step(true, 0x8000A001, true);
    assert(shown == "あい" && shown_id == 0x2001 && shown_flags == 0x8000); // ID の上位印は含めない
    step(false, 0x8000A001, true); // 部屋の移動・OFF
    assert(!label::Visible());
    step(true, 0x2001, true); // 戻る時は必ず今の値から出す
    assert(shown == "あい");

    // 番号・旗・名称の独立した文字命令。書体の準備が無ければ何も出さず再試行する。
    auto canvas = std::make_unique<renderer::TopCanvas>();
    canvas->Begin(renderer::Screen::Top);
    assert(!label::Paint(*canvas) && !canvas->View().Count());
    font_fixture::Font font;
    gohan::game::SetLoadedUiFontForHost(&font.res);
    const auto text = [](const auto &view, unsigned i) {
        return std::u16string_view{view.header.Text(view.commands[i]), view.commands[i].length};
    };
    assert(label::Paint(*canvas));
    auto drawn = canvas->View();
    assert(drawn.Count() == 3 && drawn.header.rectangles == 1 && drawn.header.texts == 2);
    assert(drawn.commands[0].kind == Kind::Rectangle && drawn.commands[1].kind == Kind::Text);
    const auto box = drawn.commands[0].bounds;
    assert(box.x == 6 && box.x + box.width <= 240 && box.y + box.height == 234);
    assert(text(drawn, 1) == u"2001" && drawn.commands[1].color == 0xFF80D8FFu);
    assert(text(drawn, 2) == u" あい" && drawn.commands[2].color == 0xFFFFFFFFu);
    assert(drawn.commands[1].font == renderer::Font::Game);
    // 番号だけ・確定不明・旗ありの区別。文字の色と順、隣接の位置を確認する。
    label::Set(true, 0x002B, 0x8000, "");
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas));
    const auto pending = canvas->View();
    assert(pending.Count() == 3 && text(pending, 1) == u"(8000)" && text(pending, 2) == u"002B");
    assert(pending.commands[1].color == 0xFFFFC060u && pending.commands[2].color == 0xFF80D8FFu);
    assert(pending.commands[2].bounds.x == pending.commands[1].bounds.x + pending.commands[1].bounds.width);
    label::Set(true, 0, 0xABCD, "不明");
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas));
    const auto unknown = canvas->View();
    assert(unknown.Count() == 4 && text(unknown, 1) == u"(ABCD)" && text(unknown, 2) == u"0000" && text(unknown, 3) == u" 不明");
    assert(unknown.commands[3].bounds.x == unknown.commands[2].bounds.x + unknown.commands[2].bounds.width);
    // 長い UTF-8 名は字の境目で切り、旗・ID を省かず上画面の枠を越えない。
    std::string longest;
    for (unsigned i = 0; i < 60; ++i) longest += "あ";
    label::Set(true, 0x002B, 0x8000, longest);
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas));
    const auto long_drawn = canvas->View();
    assert(long_drawn.Count() == 4 && text(long_drawn, 1) == u"(8000)" && text(long_drawn, 2) == u"002B");
    assert(long_drawn.commands[0].bounds.x == 6);
    assert(long_drawn.commands[0].bounds.x + long_drawn.commands[0].bounds.width <= 240);
    assert(long_drawn.commands[3].scale < gohan::game::lyt::GameFontScaleUnit * 9 / 16);
    // 地図が左へ広がる時も範囲内に収め、番号ではなく末尾の名前だけを短くする。
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas, 180));
    const auto narrow = canvas->View();
    assert(narrow.Count() == 4 && narrow.commands[0].bounds.x == 6);
    assert(narrow.commands[0].bounds.x + narrow.commands[0].bounds.width <= 180);
    assert(text(narrow, 1) == u"(8000)" && text(narrow, 2) == u"002B");
    assert(narrow.commands[3].length < gohan::core::limits::RendererChars);
    const auto *name = narrow.header.Text(narrow.commands[3]);
    assert(name[0] == u' ');
    for (unsigned i = 1; i < narrow.commands[3].length; ++i) assert(name[i] == u'あ');
    // 番号だけが入る極端な幅。空白文字だけの名前は残さない。
    constexpr unsigned min_scale = gohan::game::lyt::GameFontScaleUnit * 9 / 20;
    const int min_width = 14 + renderer::MeasureText("(8000)", min_scale, renderer::Font::Game) +
        renderer::MeasureText("002B", min_scale, renderer::Font::Game);
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas, min_width));
    const auto only_numbers = canvas->View();
    assert(only_numbers.Count() == 3 && text(only_numbers, 1) == u"(8000)" && text(only_numbers, 2) == u"002B");
    canvas->Begin(renderer::Screen::Top);
    assert(!label::Paint(*canvas, min_width - 1) && !canvas->View().Count());
    assert(!label::Paint(*canvas, 6) && !canvas->View().Count());
    assert(!label::Paint(*canvas, -1) && !canvas->View().Count());

    // 実際の通知列を同じ器へ後から描く。最大7件が重なる間もラベルは先頭、右の通知とは重ならない。
    namespace menu = gohan::menu;
    menu::NoticeQueue notices;
    constexpr auto interval = menu::timing::kNoticeSpawnMs;
    for (unsigned i = 0; i < menu::NoticeQueue::kCapacity; ++i) notices.Add({"A", "BC", false}, i * interval);
    constexpr auto settled = (menu::NoticeQueue::kCapacity - 1) * interval + menu::timing::kNoticeEnterMs;
    for (auto now : {settled, settled + 32u, settled + 64u}) {
        canvas->Begin(renderer::Screen::Top);
        assert(label::Paint(*canvas));
        gohan::features::menu_screen::CanvasSurface surface(*canvas, renderer::Screen::Top);
        notices.Draw(surface, now, false);
        const auto view = canvas->View();
        assert(view.Count() > 4 && view.header.texts == 3 + menu::NoticeQueue::kCapacity * 2);
        assert(view.commands[0].bounds.x == 6 && view.commands[0].bounds.x + view.commands[0].bounds.width <= 240);
        assert(text(view, 1) == u"(8000)" && text(view, 2) == u"002B");
        for (std::size_t i = 4; i < view.Count(); ++i) assert(view.commands[i].bounds.x >= 246);
        assert(!surface.dropped() && !surface.truncated());
        assert(view.header.estimatedBytes <= gohan::core::limits::RendererRecordBytes * gohan::core::limits::RendererRecordPercent / 100);
        std::printf("feet + 7 notices: rectangles=%zu texts=%zu estimated=%zu\n", view.header.rectangles,
                    view.header.texts, view.header.estimatedBytes);
    }
    canvas->Begin(renderer::Screen::Bottom);
    assert(!label::Paint(*canvas) && !canvas->View().Count());
    label::Set(false, 0, 0, {});
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas) && !canvas->View().Count());
    gohan::game::SetLoadedUiFontForHost(nullptr);
    // 実装の入口（項目の Patch と毎フレーム登録）から切替・足元変更・取得失敗を確認。
    namespace feature = gohan::features::feet_name;
    namespace frame = gohan::core::frame;
    const auto &entry = feature::Feature();
    const auto bindings = feature::Bindings();
    assert(bindings.size() == 1 && bindings[0].behavior == menu::Behavior::State);
    const auto patch = bindings[0].patch;
    assert(entry.Wire() && !patch.is_active());
    frame::Dispatch();
    assert(game_reads == 0 && game_names == 0 && !label::Visible());
    assert(patch.set(true) == menu::Result::Ok);
    frame::Dispatch();
    assert(game_reads == 1 && game_names == 1 && label::Visible());
    const auto first_revision = label::Revision();
    game_item = 0x2002;
    frame::Dispatch();
    assert(game_reads == 2 && game_names == 2 && label::Revision() != first_revision);
    game_available = false;
    frame::Dispatch();
    assert(!label::Visible() && game_names == 2);
    game_available = true;
    frame::Dispatch();
    assert(label::Visible());
    assert(patch.set(false) == menu::Result::Ok);
    frame::Dispatch();
    assert(!patch.is_active() && !label::Visible() && game_reads == 4);
    assert(patch.set(true) == menu::Result::Ok);
    frame::Dispatch();
    assert(label::Visible() && game_reads == 5);
    entry.Shutdown();
    assert(!label::Visible());
    label::Set(true, 0x20, 0, "A");
    assert(!label::Visible());
    frame::Dispatch();
    assert(game_reads == 5 && patch.set(true) == menu::Result::Unsupported);
    std::puts("feet name: OK");
}
