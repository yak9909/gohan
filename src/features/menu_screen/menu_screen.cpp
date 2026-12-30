#include "features/menu_screen/menu_screen.hpp"
#include "features/menu_screen/dev_panels.hpp"
#include "ui/native_panel_input.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/mailbox.hpp"
#include "core/request.hpp"
#include "core/signal.hpp"
#include "features/menu_screen/canvas_surface.hpp"
#include "features/menu_screen/desktop_session.hpp"
#include "features/menu_screen/persist_image.hpp"
#include "features/menu_screen/persist_policy.hpp"
#include "game/input_hook.hpp"
#include "menu/engine.hpp"
#include "menu/open_request.hpp"
#include "menu/persist.hpp"
#include "menu/persist_status.hpp"
#include "menu/shell.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/candidate_bar.hpp"
#include "ui/pick_bar.hpp"
#include "ui/feet_label.hpp"
#include "ui/island_overlay.hpp"
#include "ui/renderer/renderer.hpp"
#include <CTRPluginFramework.hpp>
#include <cstdint>
#include <optional>

namespace gohan::features::menu_screen {
using menu::u8;
using menu::u32;
namespace {
namespace renderer = ui::renderer;
namespace input = ui::input;

constexpr renderer::Screen kScreen = renderer::Screen::Top;
// 入力の順序（menu の key）と ui の button が同じであること。
static_assert(menu::key::ZL == input::button::ZL && menu::key::L == input::button::L &&
              menu::key::R == input::button::R && menu::key::ZR == input::button::ZR &&
              menu::key::Up == input::button::Up && menu::key::Down == input::button::Down &&
              menu::key::Left == input::button::Left && menu::key::Right == input::button::Right &&
              menu::key::A == input::button::A && menu::key::B == input::button::B &&
              menu::key::X == input::button::X && menu::key::Y == input::button::Y &&
              menu::key::Select == input::button::Select && menu::key::Start == input::button::Start);

// 中身はゲームの描画スレッド（毎フレームの処理）だけが触る。
menu::Engine engine(menu::kMenuItems, menu::kMenuItemCount);
menu::Shell shell(engine, {400});
renderer::TopCanvas canvas;
renderer::BottomCanvas bottom_canvas; // 下画面の数字のキー（一覧・デスクトップ）
bool enable_requested = false;
bool drawn = false;
bool bottom_drawn = false;
// デスクトップ型メニュー（段 3、開発版の入口から開く）。下画面は借りず、タッチをカーソルに使う。
DesktopSession desktop;
namespace block = core::input_block;
core::SpinMutex demand_mutex;
core::Signal running;
bool demanding = false;
block::Owner menu_owner, settings_owner, desktop_owner;
// 押し切るボタン（DeferKeys）の値を、遮断の部品のビットとしてそのまま使う。
static_assert(menu::key::ZL == block::part::ZL && menu::key::L == block::part::L && menu::key::R == block::part::R &&
              menu::key::ZR == block::part::ZR && menu::key::Up == block::part::Up && menu::key::Down == block::part::Down &&
              menu::key::Left == block::part::Left && menu::key::Right == block::part::Right && menu::key::A == block::part::A &&
              menu::key::B == block::part::B && menu::key::X == block::part::X && menu::key::Y == block::part::Y &&
              menu::key::Select == block::part::Select && menu::key::Start == block::part::Start);

// 次の起動に持ち越す物（7.3・7.4）。読み込みは Wire の中で 1 回、保存はゲームのスレッドが頼み、作業のスレッドが書く。
using CTRPluginFramework::GohanData;
using CTRPluginFramework::Task;
// Busy の上限（1 ms ずつ待つ）。CTRPF のメニューの間はゲームのスレッドが止まるので、上限で必ず戻る。
constexpr unsigned kBusyAttempts = 100;
// 終了の時に、動いている保存の作業が書き切るのを待つ上限（1 ms ずつ、約 1 秒）。ゲームの終了の直前の保存を落とさないため。
// Busy の上限とは別。StopSavingForExit が終了の合図で待つので、CTRPF が fs を閉じる前に戻る。作業が止まったままでも、ここで必ず戻る。
constexpr unsigned kSaveWaitAttempts = 1000;
// 読み込みの検査（Wire の中）と写しの組み立て（毎フレームの処理）で使う。両方は重ならない（読み込みは登録より前）。
menu::persist::Saved saved;
Image staging;                      // 写しの組み立て（ゲームのスレッドだけ）
SavePolicy save_policy;             // ゲームのスレッド（Gate() の中だけ）
std::optional<Task> save_task;      // 作業のスレッド（Wire で作る。静的な初期化では CTRPF を使わない）
menu::persist::SaveStats save_stats; // 作業のスレッドだけが書く
menu::persist::SaveStats observed;   // ゲームのスレッドが読んだ結果（失敗の観測）
u32 observed_generation = 0;

void SleepOneMs() { CTRPluginFramework::Sleep(CTRPluginFramework::Milliseconds(1)); }

// 書き手（GohanData::Save の中。作業のスレッドか、CTRPF のメニューのスレッド）。最新の写しを写す。
void WriteSection(std::vector<u8> &out) {
    if (!CopyLatest(Latest(), out, SleepOneMs, kBusyAttempts)) return;
    // 状態表示の「最後の大きさ」は、書けた時だけ更新する。Busy の間は待って出し直す。
    for (unsigned n = 0; n < kBusyAttempts; ++n) {
        if (menu::persist::PublishWrittenSize(static_cast<u32>(out.size()))) return;
        SleepOneMs();
    }
}

// 読み手（Wire の中。GohanData::Load から同じスレッドで呼ばれる）。欄が正しい時だけ戻す。
// 偽（大きさ 0・壊れた欄）なら何もしない。そのまま Restore すると、押し切るボタンが「なし」になるため。
void ReadSection(const u8 *data, u32 size) {
    if (!menu::persist::Decode(data, size, menu::kMenuItems, menu::kMenuItemCount, engine.PersistRules(), saved)) return;
    engine.Restore(saved);
}

// 作業のスレッド: 写しを書く。結果を数えて、状態表示と失敗の後の頼み直しに渡す。
std::int32_t SaveRun(void *) {
    const bool ok = GohanData::Save();
    ++save_stats.saves;
    if (!ok) ++save_stats.failures;
    for (unsigned n = 0; n < kBusyAttempts; ++n) {
        if (menu::persist::PublishSaveStats(save_stats)) break;
        SleepOneMs();
    }
    return 0;
}

// 写しを作って Mailbox へ出す（ゲームのスレッド）。Busy なら偽（次のフレームで出し直す）。
bool PublishCapture() {
    engine.Capture(saved);
    const std::size_t size = menu::persist::Encode(saved, menu::kMenuItems, menu::kMenuItemCount, staging.bytes,
                                                   sizeof(staging.bytes));
    // 大きさは静的に検査している（PersistBytes に収まる）。入らないのは表の誤りなので、この頼みは出さずに終える。
    if (size == 0) return true;
    staging.size = static_cast<u32>(size);
    return Latest().TryPublish(staging);
}

// メニューを閉じ切り、確認・入力の枠も無い（保存を頼む条件）。Shell の公開の値だけを読む。
bool Settled(u32 now) { return !engine.Visible() && !shell.Modal() && !shell.panel().Visible(now); }

// 保存の時機（7.3）。毎フレームの処理の最後に呼ぶ。Start は頼んだ時だけ試し、失敗した・Busy の時は次のフレームで試す。
void SaveStep(u32 now) {
    if (!Gate().TryEnter()) return; // 終了の処理が取っている
    if (!Gate().Stopped()) {
        menu::persist::ReadSaveStats(observed, observed_generation);
        SaveView view;
        view.revision = engine.Revision();
        view.erase_count = engine.EraseCount();
        view.failures = observed.failures;
        view.visible = engine.Visible();
        view.settled = Settled(now);
        if (save_policy.WantsPublish(view) && PublishCapture()) save_policy.Published(view);
        if (save_policy.WantsStart() && save_task->Start() == 0) save_policy.Started();
    }
    Gate().Leave();
}

// フレームの最後だけが要求を更新する。Busy は次のフレームで再送する。
void PublishDemand() {
    if (!demand_mutex.TryLock()) return;
    if (running.Get()) {
        if (menu_owner.slot == 0xFF) block::Global().Acquire("menu", menu_owner);
        if (settings_owner.slot == 0xFF) block::Global().Acquire("settings", settings_owner);
        if (desktop_owner.slot == 0xFF) block::Global().Acquire("desktop", desktop_owner);
        if (menu_owner.slot != 0xFF) block::Global().Set(menu_owner, shell.InputDemand());
        if (desktop_owner.slot != 0xFF) block::Global().Set(desktop_owner, desktop.Demand());
        // 押し切るボタンは設定の値（既定は START だけ）。ボタンのビットは入力と同じ並びなので、そのまま渡す。
        if (settings_owner.slot != 0xFF) block::Global().Set(settings_owner, {0, static_cast<block::Mask>(engine.DeferKeys())});
    }
    demand_mutex.Unlock();
}

// 設定の「左・右クリックのボタン」（複数選択。選択肢の順は spec の options と同じ）をボタンのビットにする。
std::uint16_t DesktopClickButtons(menu::MenuId id) {
    namespace b = ui::input::button;
    constexpr std::uint16_t kOptions[] = {b::R, b::L, b::ZR, b::ZL, b::A, b::B, b::X, b::Y};
    menu::s32 mask = 0;
    if (!engine.ReadSetting(static_cast<menu::u16>(id), mask)) return 0;
    std::uint16_t buttons = 0;
    for (unsigned i = 0; i < sizeof(kOptions) / sizeof(kOptions[0]); ++i)
        if (mask & (1 << i)) buttons = static_cast<std::uint16_t>(buttons | kOptions[i]);
    return buttons;
}

core::Request<bool> toggle_request;
core::Mailbox<bool> active_box;

void FrameStep() {
    menu::Notice notice;
    if (menu::TakeNotice(notice)) shell.Notify(notice, input::NowMs());
    if (!running.Get()) return;
    input::Snapshot pad = input::Read();
    {
        // スライドパッドはゲームの入力の取り込みから（デスクトップのカーソルに使う）。
        const auto game_input = game::ReadInputSnapshot();
        pad.slide_x = game_input.slide_x;
        pad.slide_y = game_input.slide_y;
    }
    menu::Input in;
    in.held = pad.buttons;
    in.touch = {pad.touching, pad.x, pad.y};
    bool toggle = false;
    toggle_request.TryTake(toggle);
    const std::uint32_t now = input::NowMs();
    // CTRPF のメニューを閉じた操作（SELECT など）は、再開した時にまだ押されている。
    // それを新しい押下として扱わないよう、再開の時点で押されているボタンは離すまで使わない。
    const bool ctrpf_resumed = game::InputTakeCtrpfResumed();
    if (ctrpf_resumed) shell.IgnoreHeld(pad.buttons);
    const bool menu_was_active = engine.Visible() || shell.Modal();
    // デスクトップが開いている間（開く途中・閉じる途中も）は、SELECT とボタンを一覧に渡さない。
    // ただし入力の枠・確認（デスクトップの操作で開いた物）が出ている間は、ボタンをその枠に渡す（R＝決定、L＝取消）。
    const bool desktop_modal = desktop.Active() && shell.Modal();
    desktop.SetClickButtons(DesktopClickButtons(menu::MenuId::SettingsDesktopLeftClick),
                            DesktopClickButtons(menu::MenuId::SettingsDesktopRightClick));
    const bool desktop_used = desktop.Step(now, pad, toggle, menu_was_active, desktop_modal, engine);
    if (desktop_used || desktop.Active()) {
        toggle = false;
        in.held = desktop_modal ? static_cast<menu::u16>(desktop.ModalButtons(
                                      static_cast<std::uint16_t>(pad.buttons & ~ui::input::button::Select),
                                      engine.Ui().kind == menu::UiKind::Key))
                                : 0;
    }
    // 閉じた SELECT が押されたままでも、次のフレームで一覧を開かない（離すまで使わない）。
    if (desktop_used) shell.IgnoreHeld(pad.buttons);
    // デスクトップの間は、確認と入力の枠をデスクトップの入力の窓が出す（一覧の枠はボタンの割り当てだけ）。
    shell.SetDeferUi(desktop.Active());
    if (menu::u16 item; menu::open_request.TryTake(item)) engine.OpenMode(item, now);
    shell.Step(now, in, toggle);
    // 閉じるフレームもメニューに譲る。押されたままの入力は一覧側で離すまで使わない。
    // デスクトップの間も同じ（カーソルのタッチとクリックのボタンが、下のエディターに効かないように）。
    ui::native_panels::PanelInput().Block(ctrpf_resumed || menu_was_active || engine.Visible() || shell.Modal() || desktop_used || desktop.Active());
#ifdef GOHAN_DEV
    dev_panels::PollCatalogDecision();
#endif
    const bool demand_active = shell.InputDemand().block != 0;
    if (demand_active && !demanding && !game::InputControllerReady()) {
        const menu::Notice notice{"入力の遮断", "遮断が無効です。\n操作がゲームにも反映されます。", true};
        shell.Notify(notice, now);
    }
    demanding = demand_active;

    // 字形・UI・窓・帯をまとめて常駐させ、閉じている間も保持する。
    // 競合した時は次のフレームで頼み直す。
    if (!enable_requested) enable_requested = renderer::SetEnabled(renderer::Client::Menu, true);
    const bool menu_need = shell.NeedsDraw(now) || desktop.Active();
    const bool menu_content = shell.ContentNeedsDraw(now) || desktop.Active();
    const bool label_need = !menu_content && ui::feet_label::Visible();
    const bool island_need = !menu_content && ui::island_overlay::Visible();
    const bool need = menu_need || label_need || island_need;
    // 足元名は通知の背面で維持する。一覧・窓が出ている間だけ上画面の枠を譲る。
    static bool label_drawn = false, menu_drawn = false, island_drawn = false;
    static auto label_revision = ui::feet_label::Revision();
    static auto island_revision = ui::island_overlay::Revision();
    const auto revision = ui::feet_label::Revision();
    const auto island_rev = ui::island_overlay::Revision();
    if (menu_need || menu_drawn || label_drawn != label_need || island_drawn != island_need ||
        (label_need && revision != label_revision) || (island_need && island_rev != island_revision) || (!need && drawn)) {
        // 自分の画面だけを描いて確定する（もう一方の画面を使う別の呼び出し元に触れない）。
        canvas.Begin(kScreen);
        bool label_painted = label_need && ui::feet_label::Paint(canvas);
        // 書体準備などで途中までしか描けなかったら、その指示を捨てて通知は通常どおりに進める。
        if (label_need && !label_painted) canvas.Begin(kScreen);
        const bool island_painted = island_need && ui::island_overlay::Paint(canvas);
        // 島表示が途中失敗しても足元名と通知を残す。失敗側だけ次のフレームで再試行。
        if (island_need && !island_painted) {
            canvas.Begin(kScreen);
            label_painted = label_need && ui::feet_label::Paint(canvas);
            if (label_need && !label_painted) canvas.Begin(kScreen);
        }
        if (menu_need) {
            desktop.DrawTop(canvas, engine); // 窓は通知・一覧の下
            CanvasSurface surface(canvas, kScreen);
            shell.Draw(surface, now);
        }
        // 確定に失敗（競合）したら、次のフレームでもう一度描いて確定する。
        if (renderer::Commit(canvas, kScreen)) {
            drawn = menu_need || label_painted || island_painted;
            label_drawn = label_painted;
            menu_drawn = menu_need;
            label_revision = revision;
            island_drawn = island_painted;
            island_revision = island_rev;
        }
    }
    // 下画面: 数値の入力の数字のキー（一覧では入力の枠と一緒に、デスクトップでは入力欄のクリックで出る）と、長押しの進み具合のバー（マップエディター）、
    // 漢字変換の候補欄（数字のキーが出ていない時だけ）。
    // しまったら空の画面を 1 回確定する。
    const bool need_bottom = desktop.BottomVisible() || shell.BottomVisible(now) || ui::pick_bar::Visible() || ui::candidate_bar::Visible();
    if (need_bottom || bottom_drawn) {
        bottom_canvas.Begin(renderer::Screen::Bottom);
        if (desktop.BottomVisible()) desktop.DrawBottom(bottom_canvas);
        else if (shell.BottomVisible(now)) {
            CanvasSurface surface(bottom_canvas, renderer::Screen::Bottom);
            shell.DrawBottom(surface, now);
        } else ui::candidate_bar::Draw(bottom_canvas);
        ui::pick_bar::Draw(bottom_canvas);
        if (renderer::Commit(bottom_canvas, renderer::Screen::Bottom)) bottom_drawn = need_bottom;
    }
    SaveStep(now);
    PublishDemand();
}

// 作業が終わるまで 1 ms ずつ、attempts 回まで待つ（1 回なら待たずに調べるだけ）。終わったら真。
// 作業が Scheduled のまま動かない時も、ここで必ず戻る。
bool WaitTask(unsigned attempts) {
    for (unsigned n = 0; n < attempts; ++n) {
        const u32 status = save_task->Status();
        if (status == static_cast<u32>(Task::Idle) || status == static_cast<u32>(Task::Finished)) return true;
        if (n + 1 < attempts) SleepOneMs();
    }
    return false;
}

// StopSavingForExit の結果。後の StopSaving が、同じ待ちを繰り返さないために読む。
core::Signal exit_tried;   // 門と作業の待ちを一通り試した
core::Signal exit_gate;    // 門を取った（以後の毎フレームの処理は入らない）
core::Signal exit_settled; // 動いている作業が無い（終わった）

// 終了（7.3）: 新しい頼みは止める。毎フレームの保存の部分（kBusyAttempts）と動いている作業（kSaveWaitAttempts）は、上限まで待つ。
// 作業が終わらなかった時は書き手を外さない（書き手を外すには CTRPF の排他を取るので、作業が中で止まっていると待つため）。
// 終了の合図で StopSavingForExit が済んでいれば、その結果を使い、待ちは繰り返さない（調べるだけ）。
void StopSaving() {
    Gate().RequestStop();
    const unsigned gate_attempts = exit_tried.Get() ? 1 : kBusyAttempts;
    const unsigned task_attempts = exit_tried.Get() ? 1 : kSaveWaitAttempts;
    // 取れたら戻さない（以後の毎フレームの処理は、TryEnter で入らない）。取れなくても、停止の要求で新しい頼みは出ない。
    if (!exit_gate.Get()) Gate().Acquire(SleepOneMs, gate_attempts);
    if (save_task && !exit_settled.Get() && !WaitTask(task_attempts)) return;
    GohanData::SetHandlers(nullptr, nullptr);
}

bool Wire() {
    menu::SetSettingsEngine(&engine);
    engine.SetReservedHotkeys(menu::key::Select);
#ifdef GOHAN_DEV
    engine.SetDevVisible(true);
    const auto bindings = dev_panels::Bindings();
    if (!engine.BindAll(bindings.data(), bindings.size())) return false;
#endif
    engine.BindSettings({static_cast<menu::u16>(menu::kSettingsRoot),
                         static_cast<menu::u16>(menu::MenuId::SettingsKeepErase),
                         static_cast<menu::u16>(menu::MenuId::SettingsKeepToggles),
                         static_cast<menu::u16>(menu::MenuId::SettingsPressThrough)});
    // 次の起動に持ち越した物を戻す（7.4）。毎フレームの処理を登録する前に、結び付けの後で 1 回だけ。
    GohanData::SetHandlers(WriteSection, ReadSection);
    GohanData::Load();
    // 戻した後の版を保存済みとする。起動直後には頼まない。
    save_policy.Begin(engine.Revision(), engine.EraseCount());
    // 作業の affinity は AppCore（コア 0 の 2 本のハンドラー）。SysCore の bit を含まない（7.3）。
    save_task.emplace(SaveRun, nullptr, Task::AppCore);
    const auto change = core::frame::Global().Add(FrameStep, 50);
    if (change.result != core::frame::Result::Queued && change.result != core::frame::Result::Unchanged) {
        GohanData::SetHandlers(nullptr, nullptr);
        return false;
    }
    running.Set();
    active_box.TryPublish(true);
    return true;
}

void Shutdown() {
    menu::SetSettingsEngine(nullptr);
    running.Set(false);
    ui::native_panels::PanelInput().Block(false);
    if (demand_mutex.TryLock()) {
        // 停止中のスレッドが表を保持していても待たない。返却できなければ枠を保持する。
        // 全体の終了では入力フックは既に停止済み。終了後に新たな Set はしない。
        if (menu_owner.slot != 0xFF) block::Global().Release(menu_owner);
        if (settings_owner.slot != 0xFF) block::Global().Release(settings_owner);
        if (desktop_owner.slot != 0xFF) block::Global().Release(desktop_owner);
        demand_mutex.Unlock();
    }
    core::frame::Global().Remove(FrameStep);
    StopSaving();
    active_box.TryPublish(false);
    // 描画の部品が先に止まっていても、要求だけは取り下げておく（失敗しても部品側が止める）。
    renderer::SetEnabled(renderer::Client::Menu, false);
}

const core::Feature feature{"menu.screen", Wire, Shutdown, core::ShutdownStage::Other};
} // namespace

const core::Feature &Feature() { return feature; }
bool BindItems(const menu::Bound *bindings, std::size_t count) { return engine.BindAll(bindings, count); }

bool RequestToggle() { return toggle_request.TrySubmit(true); }
// 開発版の入口（ゲームの描画スレッド、エンジンの実行の中から）。一覧を閉じた後に開く。
void RequestDesktopForDev() { desktop.RequestOpen(); }

void RequestStopSaving() { Gate().RequestStop(); }
void StopSavingForExit() {
    if (exit_tried.Get()) return;
    Gate().RequestStop();
    // Wire が済んでいなければ、作業はまだ無い。停止の要求だけ置く（以後の保存の頼みは出ない）。後の Shutdown が待つ。
    if (!running.Get()) return;
    if (Gate().Acquire(SleepOneMs, kBusyAttempts)) exit_gate.Set();
    if (WaitTask(kSaveWaitAttempts)) exit_settled.Set();
    exit_tried.Set();
}

bool ShouldOpenCtrpfMenu() {
    // 読み手は CTRPF のメニューのスレッドだけ。
    static bool active = false;
    static std::uint32_t generation = 0;
    active_box.ReadIfNew(active, generation);
    if (!active || (input::Read().buttons & input::button::Up) != 0) return true;
    return renderer::ReadStatus() != renderer::Status::Ready;
}
} // namespace gohan::features::menu_screen
