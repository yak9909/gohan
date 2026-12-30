#include "features/unlock_works/unlock_works.hpp"
#include "game/unlock_works.hpp"
#include "menu_ids.hpp"
#include <array>
#include <cassert>
#include <cstdio>

namespace {
using namespace gohan::game;
using namespace gohan::game::unlock_works;
// 建物数・構造物・看板と次の保存欄を持つ領域。変更を許すのは解放フラグだけ。
struct Building {
    std::array<std::uint8_t, 0x44B0> before{};
    Flags flags{};
    std::array<std::uint8_t, 64> after{};
};
static_assert(offsetof(Building, flags) == 0x44B0);
Building town;
bool available = false, ready = false, supported = true;
unsigned executions = 0;
}
namespace gohan::game::unlock_works {
// 実機の取得と安全確認を差し替える。実際のメニューの結び付きから純粋な更新を呼ぶ。
bool Wire() { return ready = supported; }
void Shutdown() { ready = false; }
Result UnlockAll() {
    ++executions;
    if (!ready) return Result::Unsupported;
    return Apply({&town.flags, available});
}
}
int main() {
    for (std::size_t i = 0; i < town.before.size(); ++i) town.before[i] = std::uint8_t(i * 37 + 19);
    for (std::size_t i = 0; i < town.after.size(); ++i) town.after[i] = std::uint8_t(i * 11 + 43);
    const auto before = town.before;
    const auto after = town.after;
    // 未使用欄はビット単位で全パターンを試す。下位は混在した初期値も含む。
    for (unsigned high = 0; high < 0x8000; ++high) {
        town.flags = {0x55555555u, 0xAAAAAAAAu, (high << 17) | (high & 0x1FFFFu)};
        const auto prior = town.flags;
        assert(Apply({nullptr, true}) == Result::NotReady);
        assert(Apply({&town.flags, false}) == Result::NotReady);
        for (unsigned i = 0; i < 3; ++i) assert(town.flags.words[i] == prior.words[i]);
        assert(Apply({&town.flags, true}) == Result::Ok);
        for (unsigned i = 0; i < FlagCount; ++i) assert(Unlocked(town.flags, i));
        assert(!Unlocked(town.flags, 81) && !Unlocked(town.flags, 96));
        assert(town.flags.words[2] == ((high << 17) | 0x1FFFFu));
        assert(town.before == before && town.after == after);
        assert(Apply({&town.flags, true}) == Result::Ok);
        assert(town.flags.words[2] == ((high << 17) | 0x1FFFFu));
    }
    namespace menu = gohan::menu;
    using FeatureSpec = menu::Spec<menu::MenuId::TownUnlockWorks>;
    static_assert(FeatureSpec::control == menu::Control::Action && FeatureSpec::behavior == menu::Behavior::Trigger);
    // メニューから直接保存しない。予約した後の適用・ホットキー確認が決まってから実行する。
    static_assert(FeatureSpec::menu == menu::MenuKind::OnApply && FeatureSpec::confirm == menu::Confirm::Hotkey);
    const auto &feature = gohan::features::unlock_works::Feature();
    const auto bindings = gohan::features::unlock_works::Bindings();
    assert(bindings.size() == 1 && bindings[0].item == static_cast<menu::u16>(menu::MenuId::TownUnlockWorks));
    assert(bindings[0].behavior == menu::Behavior::Trigger);
    town.flags = {0, 0, 0xA0000000};
    assert(feature.Wire() && executions == 0); // 起動時に何もしない。
    assert(town.flags.words[0] == 0 && town.flags.words[1] == 0 && town.flags.words[2] == 0xA0000000);
    // 確認を取り消す場合は呼出しなし。利用できない場面では呼ばれても何もしない。
    assert(bindings[0].trigger.run() == menu::Result::NotReady);
    assert(town.flags.words[0] == 0 && town.flags.words[1] == 0 && town.flags.words[2] == 0xA0000000);
    available = true;
    assert(bindings[0].trigger.run() == menu::Result::Ok);
    assert(town.flags.words[0] == Masks[0] && town.flags.words[1] == Masks[1] && town.flags.words[2] == (0xA0000000u | Masks[2]));
    feature.Shutdown();
    assert(bindings[0].trigger.run() == menu::Result::Unsupported);
    assert(town.before == before && town.after == after); // 終了しても解放値を巻き戻さない。
    supported = false;
    assert(feature.Wire() && bindings[0].trigger.run() == menu::Result::Unsupported);
    std::puts("public works unlock: all 81 flags, preserved reserved bits and neighbours, confirmed trigger: OK");
}
