#include "features/room_interior/room_interior.hpp"
#include "core/files.hpp"
#include "core/format.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "game/hook_batch.hpp"
#include "game/room_copy.hpp"
#include "game/room_interior.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/native_panel_input.hpp"
#include <cstdio>
#include <cstring>

// 内装の保存・読み込み・交換（メニューの項目）と、模様替えの画面での長押しの複製（家具リストの項目が ON の間だけ）。
namespace gohan::features::room_interior {
namespace {
namespace interior = game::room_interior;
namespace copy = game::room_copy;
namespace block = core::input_block;
namespace button = ui::input::button;
constexpr const char *Title = "部屋の内装";
bool ready = false;
block::Owner input_owner;
block::Mask others = 0; // ほかの画面が止めている区分。読めなかったフレームは前の値を使う
bool touch_capture = false, was_choosing = false;
int slot = 1; // 始めた時の保存枠。途中でメニューの値を変えても、書き戻す先は替わらない

// SD の読み書き。裏の作業が終わるまで次を始めないので、控えは 1 つで足りる。
struct Transfer {
    enum class State { Idle, Queued, Running } state = State::Idle; // Queued = 受け付けられるまで毎フレーム頼む
    bool ok = false, read = false;
    bool Busy() const { return state != State::Idle; }
    interior::Kind kind = interior::Kind::Load; // 読み終えたら始める操作
    char path[128]{};
    interior::Snapshot data{};
} transfer;

void Tell(const char *text, bool red) { menu::PostText(Title, text, red); }
void Work(void *) {
    auto &t = transfer;
    auto *bytes = reinterpret_cast<std::uint8_t *>(&t.data);
    if (!t.read) {
        t.ok = core::files::WriteChecked(t.path, {bytes, sizeof(t.data)});
        return;
    }
    const auto file = core::files::ReadChecked(t.path, sizeof(t.data));
    t.ok = file && file.size == sizeof(t.data);
    if (!t.ok) return;
    std::memcpy(bytes, file.data.get(), sizeof(t.data));
    t.ok = game::room_layout::Valid(t.data);
}
void Done(void *) {
    auto &t = transfer;
    t.state = Transfer::State::Idle;
    if (!t.read) return interior::Answer(t.ok); // 部屋が変わって終わっていれば捨てられる
    if (!ready) return;
    if (!t.ok) return Tell("保存した内装を読めませんでした。", true);
    if (!interior::Start(t.kind, &t.data)) Tell("今は使えません。", true);
}
void Discard(void *) { transfer.state = Transfer::State::Idle; }
void StepTransfer() {
    auto &t = transfer;
    if (t.state != Transfer::State::Queued) return;
    if (!t.read && !interior::Busy()) t.state = Transfer::State::Idle; // 待っている間に部屋が変わって終わった
    else if (core::jobs::Submit({nullptr, Work, Done, Discard})) t.state = Transfer::State::Running;
}
// number 0 は、変える前の内装の退避。
bool Prepare(int number, bool read) {
    auto &t = transfer;
    if (t.Busy()) return false;
    char name[32];
    if (number) std::snprintf(name, sizeof(name), "interior_%d.bin", number);
    else std::snprintf(name, sizeof(name), "interior_rollback.bin");
    if (!core::files::TitlePath(t.path, sizeof(t.path), name)) return false;
    t.read = read;
    t.state = Transfer::State::Queued;
    return true;
}
void Write(int number) {
    if (!transfer.Busy()) transfer.data = interior::Before();
    if (!Prepare(number, false)) interior::Answer(false);
}

void Handle(interior::Ask ask) {
    switch (ask) {
    case interior::Ask::None: return;
    case interior::Ask::Save:
    case interior::Ask::Exchange: return Write(slot);
    case interior::Ask::Backup: return Write(0);
    case interior::Ask::Confirm: {
        char text[core::limits::MenuText];
        std::snprintf(text, sizeof(text), "部屋のサイズが違います。\n部屋からはみ出す家具%u個を削って配置しますか？", interior::Clipped());
        if (!menu::Ask({text, "配置", interior::Answer})) interior::Answer(false);
        return;
    }
    }
}
void Report(interior::End end) {
    using interior::End;
    if (end == End::None) return;
    menu::CancelAsk(); // 部屋が変わって終わった時は、聞いたままになっている
    switch (end) {
    case End::None: return;
    case End::Saved: return Tell("部屋の内装を保存しました。", false);
    case End::Loaded: return Tell("保存した内装を部屋へ反映しました。", false);
    case End::Swapped: return Tell("保存枠と部屋の内装を入れ替えました。", false);
    case End::Cancelled: return Tell("内装の変更をやめました。", false);
    case End::NotReady: return Tell("家具の操作を終え、自分の部屋で使ってください。", true);
    case End::Invalid: return Tell("保存した内装の配置が正しくありません。", true);
    case End::SaveFailed: return Tell("内装を保存できませんでした。", true);
    case End::BackupFailed: return Tell("変更前の内装を保存できませんでした。", true);
    case End::RoomChanged: return Tell("部屋が変わったため処理を中止しました。", true);
    case End::ChangeFailed: return Tell("内装を変更できませんでした。", true);
    case End::Restored: return Tell("変更できなかったため、元の内装へ戻しました。", true);
    case End::RestoreFailed: return Tell("復元できませんでした。変更前の内装はSDに保存してあります。", true);
    case End::RestoreInvalid: return Tell("復元データを確認できませんでした。", true);
    }
}

void Step() {
    const auto pad = ui::input::Read();
    const auto down = [&pad](std::uint16_t bit) { return (pad.buttons & bit) != 0; };
    block::Global().ReadOthers(input_owner, others);
    if (interior::Busy() || transfer.Busy()) {
        copy::Cancel();
        const auto end = interior::Step();
        Handle(interior::TakeAsk());
        Report(end);
        StepTransfer();
    } else if (!copy::Step({ui::native_panels::PanelInput().Blocked() || (others & block::part::Touch) != 0,
                            {down(button::A), down(button::B), down(button::Up), down(button::Down), down(button::Left), down(button::Right)},
                            pad.touching, pad.x, pad.y}))
        Tell("複製を置ける場所や空きがありません。", true);
    const bool choosing = copy::Choosing(), busy = interior::Busy() || transfer.Busy();
    // 窓を開いた時の指は、離すまでゲームへ渡さない。
    if (choosing && !was_choosing) touch_capture = true;
    was_choosing = choosing;
    if (!pad.touching) touch_capture = false;
    block::Global().Set(input_owner, {choosing || busy ? block::group::Everything : touch_capture ? block::part::Touch : 0, 0});
}

menu::Result Run(interior::Kind kind) {
    if (!ready) return menu::Result::Unsupported;
    if (interior::Busy() || transfer.Busy() || copy::Choosing()) return menu::Result::Busy;
    menu::s32 value = 1;
    if (!menu::ReadSetting(static_cast<menu::u16>(menu::MenuId::GameIndoorInteriorSlot), value)) return menu::Result::Failed;
    slot = int(value);
    if (kind == interior::Kind::Save) return interior::Start(kind, nullptr) ? menu::Result::Ok : menu::Result::Failed;
    transfer.kind = kind;
    return Prepare(slot, true) ? menu::Result::Ok : menu::Result::Failed;
}
menu::Result Save() { return Run(interior::Kind::Save); }
menu::Result Load() { return Run(interior::Kind::Load); }
menu::Result Swap() { return Run(interior::Kind::Swap); }

void Stop() {
    game::PausedGame pause;
    copy::Shutdown();
    interior::Shutdown();
}
bool Wire() {
    if (interior::Wire() != game::Result::Ok || copy::Wire() != game::Result::Ok ||
        block::Global().Acquire("room interior", input_owner) != block::Result::Ok) {
        Stop();
        return false;
    }
    // 家具リスト（57）と室内カメラ（58）が、入力の止めを同じフレームで見られるように先に動く。
    const auto result = core::frame::Global().Add(Step, 56).result;
    if (result != core::frame::Result::Queued && result != core::frame::Result::Unchanged) {
        Stop();
        block::Global().Release(input_owner);
        return false;
    }
    ready = true;
    return true;
}
void Shutdown() {
    ready = false;
    core::frame::Global().Remove(Step);
    Stop();
    block::Global().Release(input_owner);
}
const core::Feature feature{"room_interior", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::GameIndoorInteriorSlot, menu::SettingValue{}),
    GOHAN_ITEM(menu::MenuId::GameIndoorInteriorSave, menu::Trigger{.run = Save}),
    GOHAN_ITEM(menu::MenuId::GameIndoorInteriorLoad, menu::Trigger{.run = Load}),
    GOHAN_ITEM(menu::MenuId::GameIndoorInteriorSwap, menu::Trigger{.run = Swap}),
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::room_interior
