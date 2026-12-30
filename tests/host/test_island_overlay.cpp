#include "game/island_identity_model.hpp"
#include "features/island_overlay/island_overlay.hpp"
#include "ui/island_overlay.hpp"
#include "font_fixture.hpp"
#include "game/lyt/renderer.hpp"
#include "core/frame.hpp"
#include <cassert>
#include <cstdio>
#include <memory>

namespace identity = gohan::game::island_identity;
namespace detail = identity::detail;
namespace ui = gohan::ui::island_overlay;
namespace renderer = gohan::ui::renderer;
namespace feature = gohan::features::island_overlay;
using identity::Snapshot;
using identity::Resident;

namespace {
constexpr std::array<char16_t, 9> Name{u'あ', u'い', 0};
constexpr identity::PlayerId Key = 0xABCD0123;
struct FakeSource {
    detail::Context context{1, 2, 3, 4, 5, 6, 7, 0x11223344, 0x67, 0, 15, 15, true};
    std::array<detail::Slot, 4> slots{{
        {7, 8, detail::MakeResident(Key, Name)},
        {8, 4, detail::MakeResident(0x22220002, Name)},
        {9, 5, detail::MakeResident(0x22220003, Name)},
        {10, 6, detail::MakeResident(0x22220004, Name)}
    }};
    unsigned contexts = 0, reads = 0;
    bool changed = false, replaced = false;
    detail::Context Current() {
        auto result = context;
        if (++contexts == 2 && changed) ++result.id;
        return result;
    }
    detail::Slot Player(const detail::Context &, unsigned slot) {
        ++reads;
        auto result = slots[slot];
        if (replaced && slot == 1 && reads == 4) ++result.resident.id;
        return result;
    }
};
unsigned requests = 0;
bool available = true;
Snapshot live{};
}
namespace gohan::game::island_identity {
bool Wire() { return true; }
bool Read(Snapshot &out) {
    ++requests;
    out = available ? live : Snapshot{};
    return available;
}
}
namespace gohan::game::lyt {
RendererMemory ReadRendererMemory() { return {}; }
InstallResult InstallRenderer(const FontResource &, BackgroundAllocation *) { return InstallResult::MissingBindings; }
bool Present(const Drawing &) { return false; }
bool DetachRenderer() { return true; }
void WaitMilliseconds(unsigned) {}
}

int main() {
    static_assert(identity::MakePlayerId(0x123, 0xABCD) == Key);
    static_assert(identity::ParsePlayerId("ABCD0123") == Key);
    static_assert(identity::ParsePlayerId("abcd0123") == Key);
    static_assert(identity::ParsePlayerId("00001234") == 0);
    static_assert(identity::ParsePlayerId("12340000") == 0);
    static_assert(identity::ParsePlayerId("0xABCD0123") == 0);
    static_assert(identity::ParsePlayerId("1234567") == 0);
    static_assert(identity::ParsePlayerId("ABCD012x") == 0);
    static_assert(identity::HexId(Key)[0] == 'A' && identity::HexId(Key)[7] == '3');
    static_assert(detail::MakeResident(Key, Name).id == Key);
    static_assert(!detail::MakeResident(0, Name).id);
    static_assert(!detail::MakeResident(Key, {u'A', u'\n', 0}).id);
    static_assert(!detail::MakeResident(Key, {u'X',u'X',u'X',u'X',u'X',u'X',u'X',u'X',u'X'}).id);
    static_assert(!detail::MakeResident(Key, {0xD800, 0}).id);
    static_assert(detail::MakeResident(Key, {0xD83D, 0xDE00, 0}).id);
    Snapshot read{};
    FakeSource source;
    assert(detail::Collect(source, read) && read.players[0].id == Key && read.players[3].id == 0x22220004);
    assert(source.reads == 8 && source.contexts == 2);
    // 途中参加した側。既存の先頭プレイヤーは保存枠7、本人は保存枠4。
    source = {};
    source.context.own = 1;
    source.context.save = source.slots[1].save;
    source.context.registered = source.context.active = 3;
    source.slots[0].mapping = 7;
    identity::VerifiedSnapshot guest{};
    assert(detail::CollectVerified(source, guest));
    assert(guest.ready == 3 && guest.snapshot.players[0].id == Key &&
           guest.snapshot.players[1].id == 0x22220002);
    source.slots[0].mapping = 8;
    assert(detail::CollectVerified(source, guest) && guest.ready == 2);
    source.slots[0].mapping = 3;
    assert(detail::CollectVerified(source, guest) && guest.ready == 2);
    static_assert(detail::IslandMapping(1,4) && detail::IslandMapping(2,5) &&
                  detail::IslandMapping(3,6) && !detail::IslandMapping(4,7));
    source = {};
    source.context.active = 1;
    assert(detail::Collect(source, read) && read.players[0].id == Key && !read.players[1].id && source.reads == 2);
    source = {};
    source.context.registered = 0b1011;
    source.slots[1].mapping = 3;
    assert(detail::Collect(source, read) && !read.players[1].id && !read.players[2].id && read.players[3].id);
    source = {};
    source.slots[1].save = source.context.save;
    source.slots[2].resident = {};
    assert(detail::Collect(source, read) && !read.players[1].id && !read.players[2].id);
    source = {};
    source.changed = true;
    assert(!detail::Collect(source, read) && read == Snapshot{});
    source = {};
    source.replaced = true;
    assert(detail::Collect(source, read) && read.players[0].id && !read.players[1].id && read.players[2].id);
    source = {};
    source.context.room = 0x68;
    assert(detail::Collect(source, read) && read.session == source.context.id);
    source = {};
    source.context.id = 0;
    assert(!detail::Collect(source, read) && read == Snapshot{} && source.reads == 0);
    source = {};
    source.context.stable = false;
    assert(!detail::Collect(source, read) && read == Snapshot{} && source.reads == 0);

    assert(!ui::Visible());
    live.session = 0x11223344;
    live.players[0] = detail::MakeResident(Key, {u'A',u'B',u'C',0});
    live.players[1] = detail::MakeResident(0x22220002, Name);
    live.players[2] = detail::MakeResident(0x22220003, {u'漢',u'字',u'漢',u'字',u'漢',u'字',u'漢',u'字',0});
    const auto &entry = feature::Feature();
    const auto bindings = feature::Bindings();
    assert(bindings.size() == 1 && bindings[0].behavior == gohan::menu::Behavior::State);
    const auto patch = bindings[0].patch;
    assert(entry.Wire() && !patch.is_active());
    gohan::core::frame::Dispatch();
    assert(!requests && !ui::Visible());
    assert(patch.set(true) == gohan::menu::Result::Ok);
    gohan::core::frame::Dispatch();
    assert(requests == 1 && ui::Visible());
    const auto revision = ui::Revision();
    gohan::core::frame::Dispatch();
    assert(requests == 2 && ui::Revision() == revision);
    auto canvas = std::make_unique<renderer::TopCanvas>();
    canvas->Begin(renderer::Screen::Top);
    assert(!ui::Paint(*canvas) && canvas->View().Count() == 0);
    font_fixture::Font font;
    gohan::game::SetLoadedUiFontForHost(&font.res);
    assert(ui::Paint(*canvas));
    const auto view = canvas->View();
    const auto text = [&](unsigned i) { return std::u16string_view{view.header.Text(view.commands[i]), view.commands[i].length}; };
    assert(view.Count() == 5 && text(1) == u"Session 11223344");
    assert(text(2) == u"ABC ABCD0123" && text(3) == u"あい 22220002");
    assert(text(4).ends_with(u"22220003"));
    assert(view.commands[0].bounds.x == 6 && view.commands[0].bounds.y == 6);
    assert(view.commands[0].bounds.x + view.commands[0].bounds.width <= 240);
    assert(view.commands[0].bounds.y + view.commands[0].bounds.height < 200);
    canvas->Begin(renderer::Screen::Bottom);
    assert(!ui::Paint(*canvas) && canvas->View().Count() == 0);
    available = false;
    gohan::core::frame::Dispatch();
    assert(!ui::Visible() && ui::Revision() != revision);
    available = true;
    gohan::core::frame::Dispatch();
    assert(ui::Visible() && requests == 4);
    assert(patch.set(false) == gohan::menu::Result::Ok && !ui::Visible());
    gohan::core::frame::Dispatch();
    assert(requests == 4 && !patch.is_active() && !ui::Visible());
    assert(patch.set(true) == gohan::menu::Result::Ok);
    gohan::core::frame::Dispatch();
    assert(ui::Visible() && requests == 5);
    feature::StopForExit();
    assert(!ui::Visible());
    ui::Set(live);
    assert(!ui::Visible());
    entry.Shutdown();
    gohan::core::frame::Dispatch();
    assert(requests == 5 && patch.set(true) == gohan::menu::Result::Unsupported);
    gohan::game::SetLoadedUiFontForHost(nullptr);
    std::puts("island overlay: native snapshot gates, identity, display, toggle, exit OK");
}
