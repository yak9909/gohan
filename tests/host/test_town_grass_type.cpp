#include "game/town_grass_type.hpp"
#include "features/town/grass_type.hpp"
#include "menu_ids.hpp"
#include <array>
#include <cassert>
#include <cstdio>

using namespace gohan::game;
using namespace gohan::game::town_grass_type;

namespace {
std::uint8_t fake_value = 1;
View fake_view{&fake_value, 1, 2, 3, true, 4, 5, 6};
Snapshot fake_snapshot;
bool wired = false;
bool readback_ok = true, readback_wrong = false;
unsigned writes = 0;
}
// メニューの実際の結び付けから、ゲームの記憶領域の代役を呼ぶ。
namespace gohan::game::town_grass_type {
bool Wire() { return wired = true; }
void Shutdown() { wired = false; fake_snapshot = {}; }
bool Read(std::int32_t *value) {
    int choice = -1;
    if (!wired || !value || !ReadChoice(fake_view, fake_snapshot, choice)) return false;
    *value = choice; return true;
}
Result Write(std::int32_t value) {
    if (!wired) return Result::Unsupported;
    return ApplyVerified(fake_view, fake_snapshot, value, [](const std::uint8_t *field, std::uint8_t &out) {
        ++writes;
        if (!readback_ok) return false;
        out = readback_wrong ? 0xFF : *field;
        return true;
    });
}
}
void Binding() {
    using namespace gohan;
    const auto &feature = features::town::grass_type::Feature();
    const auto bindings = features::town::grass_type::Bindings();
    assert(feature.Wire() && bindings.size() == 1);
    const auto &item = bindings.front();
    assert(item.item == static_cast<menu::u16>(menu::MenuId::TownGrassType));
    assert(item.behavior == menu::Behavior::Value && item.source == menu::Source::Game);
    menu::s32 value = -1;
    assert(item.game.read(&value) && value == 1 && writes == 0);
    // 取り消し時は適用を呼ばない。再度開いて適用すると選んだ種類に替わる。
    assert(item.game.read(&value) && value == 1 && writes == 0);
    assert(item.game.write(2) == menu::Result::Ok && fake_value == 2 && writes == 1);
    assert(item.game.read(&value) && value == 2);
    fake_view.safe = false;
    assert(item.game.write(0) == menu::Result::NotReady && writes == 1 && fake_value == 2);
    fake_view.safe = true;
    assert(item.game.read(&value) && value == 2);
    readback_ok = false;
    assert(item.game.write(0) == menu::Result::Failed && writes == 2);
    assert(item.game.write(2) == menu::Result::NotReady); // 読戻し失敗で控えを無効にした。
    readback_ok = true;
    assert(item.game.read(&value) && value == 0);
    readback_wrong = true;
    assert(item.game.write(1) == menu::Result::Failed && writes == 3);
    feature.Shutdown();
    assert(!item.game.read(&value) && item.game.write(1) == menu::Result::Unsupported);
}
int main() {
    Binding();
    // 形状と隣接する海・崖・区画・濃度を含む代役。指定の一バイトのみ変更する。
    std::array<std::uint8_t, 6> buffer{1, 2, 0, 97, 255, 5};
    const auto initial = buffer;
    View view{&buffer[1], 1, 2, 3, true, 4, 5, 6};
    Snapshot snapshot;
    int current = -1;
    assert(ReadChoice(view, snapshot, current) && current == 2);
    assert(buffer == initial); // メニューを開いて取り消した時は Read だけ。
    for (const int next : {0, 1, 2, 1, 1, 0}) {
        auto expected = initial; expected[1] = static_cast<std::uint8_t>(next);
        assert(ApplyChoice(view, snapshot, next) == Result::Ok && buffer == expected);
        assert(ReadChoice(view, snapshot, current) && current == next);
    }
    const auto before = buffer;
    assert(ApplyChoice(view, snapshot, -1) == Result::Unsupported && buffer == before);
    assert(ApplyChoice(view, snapshot, Count) == Result::Unsupported && buffer == before);
    auto altered = view;
    for (const auto why : {0, 1, 2, 3, 4, 5, 6, 7}) {
        altered = view;
        switch (why) {
        case 0: altered.safe = false; break; // セーブ/通信中/遷移など
        case 1: altered.field = nullptr; break;
        case 2: altered.owner++; break;
        case 3: altered.scene++; break;
        case 4: altered.actor++; break;
        case 5: altered.player_id++; break;
        case 6: altered.town_id++; break;
        case 7: altered.net++; break;
        }
        assert(ReadChoice(view, snapshot, current));
        assert(ApplyChoice(altered, snapshot, 2) == Result::NotReady && buffer == before);
        assert(ApplyChoice(view, snapshot, 2) == Result::NotReady); // 失敗時に控えを捨てる
    }
    std::uint8_t other = 0;
    assert(ReadChoice(view, snapshot, current));
    altered = view; altered.field = &other;
    assert(ApplyChoice(altered, snapshot, 2) == Result::NotReady && !other && buffer == before);
    assert(ReadChoice(view, snapshot, current));
    buffer[1] = 2;
    assert(ApplyChoice(view, snapshot, 1) == Result::NotReady && buffer[1] == 2);
    buffer[1] = 3;
    assert(!ReadChoice(view, snapshot, current));
    assert(ApplyChoice(view, snapshot, 0) == Result::NotReady && buffer[1] == 3);
    assert(!ReadChoice({}, snapshot, current));
    std::puts("town grass type: OK");
}
