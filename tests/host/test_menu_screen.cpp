// ゲーム中のメニュー（毎フレームの処理 → 入力 → メニューの画面 → ui::renderer の描画指示）を、
// 入力と時計とゲーム側の描画の代役で通して試験する。実機の代わりにはならない。
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "features/menu_screen/menu_screen.hpp"
#include "game/lyt/renderer.hpp"
#include "game/map_collapse_model.hpp"
#include "menu/sample_items.hpp"
#include "menu/notice.hpp"
#include "ui/renderer/renderer.hpp"
#include "ui/feet_label.hpp"
#include "ui/island_overlay.hpp"
#include "font_fixture.hpp"
#include "ui/native_panel_input.hpp"
#include <CTRPluginFramework.hpp>
#include <cassert>
#include <cstdio>
#include <string>

namespace gohan::core::input_block {
struct TableTestAccess { static SpinMutex &Mutex(Table &table) { return table.mutex_; } };
}

namespace gohan::game::lyt {
RendererMemory ReadRendererMemory() { return {}; }
namespace {
Drawing presented;
int presents = 0;
} // namespace
InstallResult InstallRenderer(const FontResource &, BackgroundAllocation *) { return InstallResult::Ready; }
bool Present(const Drawing &drawing) {
    presented = drawing;
    ++presents;
    return true;
}
bool DetachRenderer() { return true; }
void WaitMilliseconds(unsigned) {}
Drawing &Last() { return presented; }
int Presents() { return presents; }
} // namespace gohan::game::lyt

namespace {
using CTRPluginFramework::Fake;
namespace menu_screen = gohan::features::menu_screen;
namespace renderer = gohan::ui::renderer;
namespace lyt = gohan::game::lyt;
namespace block = gohan::core::input_block;
block::Effective Demand() {
    block::Effective value; std::uint32_t generation = 0;
    assert(block::Global().Read(value, generation) == gohan::core::MailRead::Updated);
    return value;
}
void Blocked(bool open) {
    const auto value = Demand();
    assert(value.block == (block::part::Select | (open ? block::group::Buttons : 0)));
    assert(value.defer == block::part::Start);
}

void Frames(int count, int step_ms = 16) {
    for (int i = 0; i < count; ++i) {
        Fake::nowMs += step_ms;
        gohan::core::frame::Dispatch();
    }
}
void Press(std::uint32_t keys) {
    Fake::keys = keys;
    Frames(2);
    Fake::keys = 0;
    Frames(2);
}

std::string Utf8(const char16_t *text, unsigned length) {
    std::string out;
    for (unsigned i = 0; i < length; ++i) {
        const char16_t c = text[i];
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) out += {static_cast<char>(0xC0 | (c >> 6)), static_cast<char>(0x80 | (c & 0x3F))};
        else out += {static_cast<char>(0xE0 | (c >> 12)), static_cast<char>(0x80 | ((c >> 6) & 0x3F)), static_cast<char>(0x80 | (c & 0x3F))};
    }
    return out;
}

bool TopHasText(const std::string &needle) {
    const auto &screen = lyt::Last().top;
    for (std::size_t i = 0; i < screen.count; ++i)
        if (screen.commands[i].kind == lyt::Kind::Text &&
            Utf8(screen.Text(screen.commands[i]), screen.commands[i].length).find(needle) != std::string::npos)
            return true;
    return false;
}
} // namespace

int main() {
    const auto &feature = menu_screen::Feature();
    assert(feature.id == "menu.screen" && feature.stage == gohan::core::ShutdownStage::Other);
    // 導入前は CTRPF のメニューを譲らない。
    assert(menu_screen::ShouldOpenCtrpfMenu());
    assert(menu_screen::BindItems(gohan::menu::sample::kBindings, gohan::menu::sample::kBindingCount));
    assert(renderer::RendererFeature().Wire() && feature.Wire());
    // 借用で競合した場合も、次のフレームで menu と settings の枠を取る。
    auto &mutex = block::TableTestAccess::Mutex(block::Global());
    mutex.Lock(); Frames(1); mutex.Unlock();
    assert(Demand().defer == 0);
    Frames(1);
    Blocked(false);
    assert(renderer::ReadStatus() == renderer::Status::Ready);
    // 自前の描画が使える間は、Select 単独を自前のメニューに譲る。Select+十字上は CTRPF のメニュー。
    assert(!menu_screen::ShouldOpenCtrpfMenu());
    Fake::keys = CTRPluginFramework::Key::DPadUp;
    assert(menu_screen::ShouldOpenCtrpfMenu());
    Fake::keys = 0;
    assert(lyt::Last().top.count == 0 && lyt::Last().bottom.count == 0);

    // 足元名は通常画面のみに合成し、名前の変化・非表示を反映する。
    font_fixture::Font feet_font;
    gohan::game::SetLoadedUiFontForHost(&feet_font.res);
    gohan::ui::feet_label::Set(true, 0x002B, 0, "あい"); Frames(3);
    assert(TopHasText("あい") && TopHasText("002B") && !TopHasText("(8000)") && lyt::Last().top.count == 3 && lyt::Last().bottom.count == 0);
    gohan::ui::feet_label::Set(true, 0x002B, 0x8000, "漢字"); Frames(3);
    assert(TopHasText("漢字") && !TopHasText("あい"));
    gohan::ui::feet_label::Set(false, 0, 0, {}); Frames(3);
    assert(lyt::Last().top.count == 0);
    gohan::ui::feet_label::Set(true, 0x002B, 0, "あい"); Frames(3);
    assert(TopHasText("あい"));
    // 島の表示と足元名は同じCanvasでも独立して更新・消去される。
    gohan::game::island_identity::Snapshot identity{};
    identity.session=0x11223344;
    identity.players[0].id=0xABCD0123;
    identity.players[0].name={u'T',u'e',u's',u't',0};
    gohan::ui::island_overlay::Set(identity); Frames(3);
    assert(TopHasText("11223344") && TopHasText("ABCD0123") && TopHasText("あい"));
    gohan::ui::feet_label::Set(false, 0, 0, {}); Frames(3);
    assert(TopHasText("11223344") && !TopHasText("あい"));
    gohan::ui::feet_label::Set(true, 0x002B, 0, "あい"); Frames(3);
    gohan::ui::island_overlay::Set({}); Frames(3);
    assert(!TopHasText("11223344") && TopHasText("あい"));
    // 複数の通知中も左下の足元名を先に描き、通知の退場だけを消す。
    assert(gohan::menu::PostText("通知A", "足元の確認")); Frames(1);
    assert(gohan::menu::PostText("通知B", "足元の確認"));
    Frames(35);
    assert(TopHasText("あい") && TopHasText("通知A") && TopHasText("通知B"));
    const auto &both = lyt::Last().top;
    assert(both.commands[0].kind == lyt::Kind::Rectangle && both.commands[0].bounds.x == 6);
    // 純正縮小地図は別の描画段。領域は左下名と重ならず、通知の背面側に置ける。
    constexpr auto mini = gohan::game::map_collapse::MiniBox;
    static_assert(mini.left >= 246 && mini.right <= 400 && mini.bottom <= 240);
    assert(both.commands[0].bounds.x + both.commands[0].bounds.width <= mini.left - 6);
    assert(both.commands[1].kind == lyt::Kind::Text && both.commands[1].bounds.x < 240);
    assert(both.rectangles <= gohan::core::limits::RendererRects && both.texts <= gohan::core::limits::RendererTexts);
    assert(both.estimatedBytes <= gohan::core::limits::RendererRecordBytes * gohan::core::limits::RendererRecordPercent / 100);
    gohan::ui::feet_label::Set(true, 0x002B, 0x8000, "漢字"); Frames(3);
    assert(TopHasText("漢字") && TopHasText("通知B") && !TopHasText("あい"));
    Frames(400);
    assert(TopHasText("漢字") && !TopHasText("通知A") && !TopHasText("通知B") && TopHasText("(8000)") && TopHasText("002B") && lyt::Last().top.count == 4);
    gohan::ui::feet_label::Set(true, 0x002B, 0, "あい"); Frames(3);

    gohan::ui::island_overlay::Set(identity); Frames(3);
    assert(TopHasText("11223344") && TopHasText("あい"));
    // 上画面にだけ描き、下画面へのタッチは何も変えない。
    // 開くフレームで Set が Busy なら古い要求が残り、次のフレームで置き直す。
    mutex.Lock(); Fake::keys = CTRPluginFramework::Key::Select; Frames(1); mutex.Unlock();
    Blocked(false);
    Fake::keys = 0; Frames(1); Blocked(true); Frames(30);
    const auto &top = lyt::Last().top;
    assert(top.count > 0 && lyt::Last().bottom.count == 0);
    assert(top.commands[0].kind == lyt::Kind::Image && top.commands[0].bounds.x == 4);
    assert(TopHasText("GOHAN") && TopHasText("見本"));
    assert(!TopHasText("あい") && !TopHasText("11223344")); // 既存メニューに描画容量を譲る
    gohan::ui::feet_label::Set(true, 0x002B, 0x8000, "漢字"); // 開いている間に足元が変わっても一覧に混ぜない
    assert(gohan::ui::native_panels::PanelInput().Blocked());
    Press(CTRPluginFramework::Key::A); Frames(15);
    assert(TopHasText("見本のフラグ") && TopHasText("OFF"));
    Fake::touching = true; Fake::touchX = 40; Fake::touchY = 70; Frames(3);
    Fake::touching = false; Frames(15);
    bool selectedFirst = false;
    for (std::size_t n = 0; n < top.count; ++n) {
        const auto &c = top.commands[n];
        selectedFirst |= c.kind == lyt::Kind::Rectangle && c.bounds.x == 26 && c.bounds.y == 29;
    }
    assert(selectedFirst && lyt::Last().bottom.count == 0);
    // 下画面の別の描画元を使っても、メニューの上画面を上書きしない。
    const auto count = top.count;
    renderer::BottomCanvas dev; dev.Begin(renderer::Screen::Bottom);
    dev.FrameRect({20, 20, 120, 40}, 0xFFFFFFFFu);
    assert(renderer::Commit(dev, renderer::Screen::Bottom) && renderer::SetEnabled(true)); Frames(3);
    assert(lyt::Last().bottom.count == 4 && lyt::Last().top.count == count);
    dev.Begin(renderer::Screen::Bottom);
    assert(renderer::Commit(dev, renderer::Screen::Bottom) && renderer::SetEnabled(false)); Frames(3);
    assert(lyt::Last().bottom.count == 0 && renderer::ReadStatus() == renderer::Status::Ready);

    // ダイアログ中も同じ枠が残る。取り消し後もメニューが開いているので残る。
    Press(CTRPluginFramework::Key::A);
    assert(menu_screen::RequestToggle()); Frames(15);
    assert(TopHasText("変更を適用")); Blocked(true);
    Press(CTRPluginFramework::Key::B); Frames(15); Blocked(true);

    // 外（開発版の CTRPF の項目）からの要求で閉じる。閉じ切ったら空の描画を確定する。
    assert(menu_screen::RequestToggle());
    Frames(15); Blocked(true);
    Press(CTRPluginFramework::Key::A); // はいで適用して閉じる。
    Blocked(false); // 退場の描画中も要求は外れる。
    assert(!gohan::ui::native_panels::PanelInput().Blocked());
    Frames(40);
    assert(TopHasText("11223344") && TopHasText("漢字"));
    gohan::ui::island_overlay::Set({}); Frames(3);
    assert(!TopHasText("11223344"));
    assert(TopHasText("漢字") && TopHasText("(8000)") && TopHasText("002B") && lyt::Last().top.count == 4 && lyt::Last().bottom.count == 0);
    gohan::ui::feet_label::Set(false, 0, 0, {}); Frames(3);
    gohan::game::SetLoadedUiFontForHost(nullptr);
    assert(lyt::Last().top.count == 0 && lyt::Last().bottom.count == 0);
    const int presents_after_close = lyt::Presents();
    Frames(5);
    assert(lyt::Presents() == presents_after_close + 5); // 描画の部品は毎フレーム、最新の確定を渡す

    // CTRPF のメニューを SELECT で閉じる。閉じた SELECT は、ゲームが再開した時にもまだ押されている。
    // 自前のメニューは、開く時に SELECT を見ていなくても（十字上だけが見えていた）、その押下で開閉しない。
    using CTRPluginFramework::Key;
    Fake::keys = Key::DPadUp; Frames(2);
    Fake::ctrpfResumed = true;
    Fake::keys = Key::Select; Frames(3);
    assert(!Fake::ctrpfResumed); // 再開の知らせは一度だけ受け取る。
    Frames(30);
    assert(lyt::Last().top.count == 0 && !TopHasText("GOHAN"));
    // 押したままの間は何度フレームが進んでも開かない。離せば、次の SELECT の押下で普通に開く。
    Fake::keys = 0; Frames(2);
    Press(Key::Select); Frames(30);
    assert(TopHasText("GOHAN") && TopHasText("見本"));
    // メニューが開いている間に CTRPF を開いて閉じる。メニューは前に閉じた時のフォルダの中から開く。
    // 再開の時に押されたままの B は、離すまでメニューに届かない（届けばフォルダから戻る）。
    assert(TopHasText("見本のフラグ"));
    Fake::ctrpfResumed = true;
    Fake::keys = Key::B; Frames(5);
    assert(TopHasText("見本のフラグ"));
    Fake::keys = 0; Frames(2);
    Press(Key::B); Frames(15);
    assert(!TopHasText("見本のフラグ"));
    // 知らせの無い時は、これまでどおり SELECT の押下で閉じる。
    Press(Key::Select); Frames(40);
    assert(lyt::Last().top.count == 0);

    // C が無くても開く。通知は開いたときの一度だけで、毎フレーム積まない。
    Fake::inputReady = false;
    Press(CTRPluginFramework::Key::Select); Frames(30); Blocked(true);
    assert(TopHasText("入力の遮断") && TopHasText("遮断が無効"));
    Frames(400); assert(!TopHasText("遮断が無効"));

    // 押し切るボタン: 設定画面（START）で選んだボタンを、遮断の要求の defer に置く。
    // 既定は START だけ。固定中の項目は空なので、設定画面の初めの行は灰色の「固定中の項目」（入れないが選べる）。
    // 下へ 3 つで「押し切るボタン」（1 つ目は「お気に入り」（0 件でも選べる）、2 つ目は「保持設定」）。
    Press(CTRPluginFramework::Key::Start); Frames(30);
    assert(TopHasText("押し切るボタン") && TopHasText("設定") && TopHasText("固定している項目はありません"));
    Press(CTRPluginFramework::Key::DPadDown); Frames(10);
    Press(CTRPluginFramework::Key::DPadDown); Frames(10);
    Press(CTRPluginFramework::Key::DPadDown); Frames(10);
    Press(CTRPluginFramework::Key::A); Frames(15); // 複数選択の枠（今は START が入っていて、カーソルは A）
    Press(CTRPluginFramework::Key::A); Frames(5);  // A を加える（A と START）。枠は開いたまま、その場で効く
    assert(Demand().defer == (block::part::A | block::part::Start));
    Press(CTRPluginFramework::Key::X); Frames(15); // X は何もしない（枠は開いたまま）
    assert(Demand().defer == (block::part::A | block::part::Start) && (Demand().block & block::group::Buttons) != 0);
    Press(CTRPluginFramework::Key::A); Frames(5);  // A を外す。押した A はゲームへ渡らない（枠が開いている間は遮断が続く）
    assert(Demand().defer == block::part::Start && (Demand().block & block::part::A) != 0);
    Press(CTRPluginFramework::Key::A); Frames(5);  // A を戻す
    assert(Demand().defer == (block::part::A | block::part::Start));
    Press(CTRPluginFramework::Key::B); Frames(15); // 閉じる。切り替えは戻らない
    assert(Demand().defer == (block::part::A | block::part::Start) && TopHasText("押し切るボタン"));
    // 設定画面を START で閉じ、一覧の元の位置へ戻す（以降の試験は一覧の上で行う）。
    Press(CTRPluginFramework::Key::Start); Frames(30);
    assert(!TopHasText("押し切るボタン") && TopHasText("GOHAN"));

    // 終了。
    // 停止中のスレッドが表を持ったままでも終了は待たない。新しい Set はもう行わない。
    const auto before_shutdown = Demand();
    mutex.Lock(); feature.Shutdown(); mutex.Unlock();
    Frames(3);
    assert(Demand().generation == before_shutdown.generation);
    feature.Shutdown(); // 返却できるときは要求も枠も外す。
    const auto after = Demand();
    assert(after.block == block::part::Select && after.defer == 0);
    assert(menu_screen::RequestToggle()); Frames(3);
    assert(Demand().generation == after.generation);
    feature.Shutdown();
    renderer::RendererFeature().Shutdown();
    Frames(1);
    assert(menu_screen::ShouldOpenCtrpfMenu());
    std::puts("menu screen: ok");
    return 0;
}
