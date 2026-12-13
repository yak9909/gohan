#include "features/world_dev/world_dev.hpp"
#ifdef GOHAN_DEV
#include "menu/notice.hpp"
#include "world/unit_cursor.hpp"
#include <CTRPluginFramework.hpp>
#include <array>
#include <cmath>
#include <string>
#include <vector>
namespace gohan::features::world_dev {
namespace {
int owner;
bool shown = false;
unsigned colour = 0;
std::vector<world::UnitCursor::Position> positions;
bool Declare() {
    // 色の形式は下位バイトから赤・緑・青。
    constexpr std::uint32_t colours[] = {16711680, 255, 16777215};
    return world::UnitCursor::Desired(&owner, true, positions, {colours[colour], 128});
}
}
void Toggle(CTRPluginFramework::MenuEntry *) {
    using Cursor = world::UnitCursor;
    if (shown) { Cursor::Release(&owner); decltype(positions){}.swap(positions); shown = false; return; }
    if (!Cursor::Acquire(&owner)) { menu::PostText("3Dカーソル", "カーソルは使用中です", true); return; }
    Cursor::Position p;
    if (!Cursor::PlayerPosition(p)) {
        Cursor::Release(&owner); menu::PostText("3Dカーソル", "プレイヤーの位置を取得できません", true); return;
    }
    const float x = std::floor(p[0] / 32) * 32 + 16, z = std::floor(p[2] / 32) * 32 + 16;
    positions.resize(9);
    unsigned n = 0;
    for (int row = -1; row <= 1; ++row) for (int col = -1; col <= 1; ++col)
        positions[n++] = {x + col * 32, std::nanf(""), z + row * 32}; // 高さは地面
    shown = Declare();
    if (!shown) Cursor::Release(&owner);
}
void Colour(CTRPluginFramework::MenuEntry *) { colour = (colour + 1) % 3; if (shown) Declare(); }
void Status(CTRPluginFramework::MenuEntry *) {
    const auto s = world::UnitCursor::Status();
    // 状態は CTRPF のダイアログで（閉じるまで残る）。
    CTRPluginFramework::MessageBox("3Dカーソルの状態",
        "段: " + std::to_string(s.stage) + "\n失敗: " + std::to_string(s.failure) +
        "\n読み込み: " + std::to_string(s.load_polls) + "\n位置: " + std::to_string(s.positions) +
        "\n描画: " + std::to_string(s.drawn) + "\n親ヒープ: " + std::to_string(s.parent_bytes) +
        "\n残した: " + std::to_string(s.retained_on_shutdown))();
}
}
#endif
