#include "features/feet_name/tracker.hpp"
#include "features/feet_name/feet_name.hpp"
#include "core/frame.hpp"
#include "game/item_names.hpp"
#include "ui/feet_label.hpp"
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
    std::snprintf(out, capacity, "%04X", unsigned(id));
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
    const auto publish = [&](std::string_view text) {
        ++updates;
        shown = text;
        label::Set(text);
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
    assert(shown == "2001" && lookups == 1 && label::Visible());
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
    assert(shown == "埋: あい" && label::Revision() != rev);
    step(true, 0x2002, true);
    assert(shown == "不明 2002");
    step(true, 0x7FFE, true);
    assert(shown.empty() && !label::Visible());
    step(true, 0x8000A001, true);
    assert(shown == "埋: あい"); // ID の上位印は名前に含めない
    step(false, 0x8000A001, true); // 部屋の移動・OFF
    assert(!label::Visible());
    step(true, 0x2001, true); // 戻る時は必ず今の値から出す
    assert(shown == "あい");

    // 同じ器に地1枚・文字1枚だけ。書体の準備が無ければ何も出さず再試行する。
    auto canvas = std::make_unique<renderer::TopCanvas>();
    canvas->Begin(renderer::Screen::Top);
    assert(!label::Paint(*canvas) && !canvas->View().Count());
    font_fixture::Font font;
    gohan::game::SetLoadedUiFontForHost(&font.res);
    assert(label::Paint(*canvas));
    auto drawn = canvas->View();
    assert(drawn.Count() == 2 && drawn.header.rectangles == 1 && drawn.header.texts == 1);
    assert(drawn.commands[0].kind == Kind::Rectangle && drawn.commands[1].kind == Kind::Text);
    const auto box = drawn.commands[0].bounds;
    assert(box.x > 300 && box.x + box.width == 394 && box.y + box.height == 234);
    assert(drawn.commands[1].font == renderer::Font::Game);
    // 長い UTF-8 名は字の境目で切り、上画面の枠を越えない。
    std::string longest;
    for (unsigned i = 0; i < 60; ++i) longest += "あ";
    label::Set(longest);
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas));
    const auto long_drawn = canvas->View();
    assert(long_drawn.Count() == 2 && long_drawn.commands[1].length == gohan::core::limits::RendererChars);
    assert(long_drawn.commands[0].bounds.x >= 6);
    canvas->Begin(renderer::Screen::Bottom);
    assert(!label::Paint(*canvas) && !canvas->View().Count());
    label::Set({});
    canvas->Begin(renderer::Screen::Top);
    assert(label::Paint(*canvas) && !canvas->View().Count());
    gohan::game::SetLoadedUiFontForHost(nullptr);
    // 実装の入口（項目の Patch と毎フレーム登録）から切替・足元変更・取得失敗を確認。
    namespace feature = gohan::features::feet_name;
    namespace frame = gohan::core::frame;
    namespace menu = gohan::menu;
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
    label::Set("A");
    assert(!label::Visible());
    frame::Dispatch();
    assert(game_reads == 5 && patch.set(true) == menu::Result::Unsupported);
    std::puts("feet name: OK");
}
