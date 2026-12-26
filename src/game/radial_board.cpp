#include "game/radial_board.hpp"
#ifdef GOHAN_DEV
#include "game/darc.hpp"
#include "game/heap.hpp"
#include "game/lyt/arc_layout.hpp"
#include "game/lyt/top_overlay.hpp"
#include "game/radial_pop.hpp"
#include "radial_layout.hpp"
#include <algorithm>
#include <cstdio>
#include <iterator>

namespace gohan::game::radial_board {
namespace {
constexpr unsigned Commands = 0xC000, CommandSpare = 0x8000, ResourceSpare = 0x1000;
constexpr std::uint8_t Priority = 0xFD; // 通知などの gohan の絵より奥
constexpr int RetireFrames = 4;                // 出すのをやめてから返すまで（GPU が読み終わるのを待つ）
constexpr unsigned FlowFrames = 40;            // 縞が 1 周期動く長さ。ゲームのタブと同じ
constexpr float Chosen = 1.15f, Follow = .4f;  // 選んだボタンの大きさ / 大きさの追い付き方
static_assert(Pop::Slots == radial_layout::Slots);
enum class Stage { Idle, Shown, Leaving, Retiring, Failed };
Stage stage = Stage::Idle;
lyt::Arc arc;
lyt::ArcLayout board;
Pop pop;
int retire = 0;
float size[radial_layout::Slots];
unsigned time = 0;
generated::NwLytPicture *stripes[radial_layout::Slots][4]; // 毎フレーム動かすので、名前で探し直さない

void Free() {
    board.Reset();
    arc.Reset();
}
bool Stripes() {
    for (int i = 0; i < radial_layout::Slots; ++i) for (int part = 0; part < 4; ++part) {
        char name[6];
        std::snprintf(name, sizeof(name), "b%d%d", i, part);
        stripes[i][part] = reinterpret_cast<generated::NwLytPicture *>(board.Find(name));
        if (!stripes[i][part]) return false;
    }
    return true;
}
bool Build() {
    darc::Writer out;
    for (const auto &image : radial_layout::Images) out.Add(image.name, {image.data, image.data + image.bytes});
    const auto pictures = out.Build();
    const auto bytes = std::uint32_t(pictures.size()) + ResourceSpare;
    if (pictures.empty() || !heap::LayoutReserveLeft() || !heap::Measure(heap::Kind::Resource, 0x80).Allows(bytes, bytes) ||
        !heap::Measure(heap::Kind::Command, 0x80).Allows(Commands + CommandSpare, Commands)) return false;
    return arc.Copy(pictures.data(), pictures.size()) &&
           board.BuildData(arc, {std::begin(radial_layout::Data), std::end(radial_layout::Data)}, Commands, Priority) && board.Find("N_All") && Stripes() && heap::LayoutReserveLeft();
}
// 縞を斜めに流す。丸は左上・右上・左下・右下の 4 枚なので、ボタンの真ん中から測って、つなぎ目をそろえる。
void Flow() {
    constexpr float Period = 8, Turn = .70710678f / Period, R = float(radial_layout::Button);
    const float go = float(++time % FlowFrames) / float(FlowFrames);
    for (int part = 0; part < 4; ++part) {
        float uv[4][2];
        for (int k = 0; k < 4; ++k) {
            const float x = float(part % 2 + k % 2 - 1) * R, y = float(part / 2 + k / 2 - 1) * R;
            uv[k][0] = (x - y) * Turn - go;
            uv[k][1] = (x + y) * Turn - go;
        }
        for (auto &button : stripes) lyt::SetUv(button[part], 1, uv);
    }
}
void Scale(generated::NwLytPane *pane, float value) {
    if (!pane) return;
    pane->scale[0] = pane->scale[1] = value;
    pane->flags &= std::uint8_t(~0x30u); // 行列を計算し直させる
}
void Draw(const View &view) {
    const int selected = view.selected;
    pop.Step(stage == Stage::Shown);
    for (int part = 0; part < 4; ++part) { // 影は大きさを変えず、濃さだけで出す。全体が広がるように見せない
        char name[6];
        std::snprintf(name, sizeof(name), "back%d", part);
        if (auto *shade = board.Find(name)) shade->alpha = std::uint8_t(float(radial_layout::ShadeAlpha) * pop.Whole());
    }
    for (int i = 0; i < radial_layout::Slots; ++i) {
        char name[4];
        const auto find = [&](char kind) { std::snprintf(name, sizeof(name), "%c%d", kind, i); return board.Find(name); };
        size[i] += ((i == selected ? Chosen : 1) - size[i]) * Follow;
        Scale(find('N'), size[i] * pop.Slot(i));
        lyt::SetVisible(find('N'), pop.Slot(i) > 0);
        lyt::SetVisible(find('G'), i == selected);
        lyt::SetVisible(find('L'), i == selected);
    }
    Flow();
    Scale(board.Find("Cross"), pop.Whole());
    lyt::SetPosition(board.Find("Cross"), view.x * float(radial_layout::Radius), view.y * float(radial_layout::Radius));
    if (!board.CommitTo(lyt::TopOverlay())) board.Commit(0);
}
} // namespace

void Step(bool live, const View &view) {
    switch (stage) {
    case Stage::Idle:
        if (!live) return;
        if (!Build()) {
            Free();
            stage = Stage::Failed;
            return;
        }
        pop.Begin();
        std::fill(std::begin(size), std::end(size), 1.0f);
        stage = Stage::Shown;
        break;
    case Stage::Shown:
        if (!live) stage = Stage::Leaving;
        break;
    case Stage::Leaving:
        if (live) stage = Stage::Shown;
        else if (pop.Gone()) {
            board.Detach();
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
    Draw(view);
}
State Now() { return stage == Stage::Shown ? State::Shown : stage == Stage::Failed ? State::Failed : stage == Stage::Idle ? State::Idle : State::Leaving; }
void Shutdown() {
    board.Detach();
    stage = Stage::Failed; // 持っている物は残す。終わる時は、ゲームの置き場ごと消える
}
} // namespace gohan::game::radial_board
#endif
