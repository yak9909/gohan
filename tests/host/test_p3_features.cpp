#include "features/pocket_items/pocket_items.hpp"
#include "features/hidden_items/hidden_items.hpp"
#include "features/drop_item/drop_item.hpp"
#include "game/pocket_items.hpp"
#include "game/feet_item.hpp"
#include "game/item_names.hpp"
#include "game/hidden_icons.hpp"
#include "game/hook_batch.hpp"
#include "game/romfs.hpp"
#include "core/frame.hpp"
#include "menu/engine.hpp"
#include "menu_ids.hpp"
#include <cassert>
#include <cstring>
#include <thread>
#include <vector>

namespace {
gohan::game::Result result = gohan::game::Result::Ok;
unsigned runs = 0, lastId = 0;
unsigned feetReads = 0; std::uint32_t feetValue = 0; bool feetReady = false;
bool iconsSettled = false, iconsAvailable = false;
gohan::game::items::HiddenMode mode = gohan::game::items::HiddenMode::Hide;
std::thread::id gameThread;
bool Pause() { return false; }
void Resume(bool) {}
}
namespace gohan::game {
namespace feet_item {
bool Read(std::uint32_t &out) {
    assert(std::this_thread::get_id() == gameThread);
    ++feetReads;
    if (!feetReady) return false;
    out = feetValue;
    return true;
}
}
const HookBackend &NativeHookBackend() {
    static const HookBackend backend{nullptr, Pause, Resume, nullptr, nullptr, nullptr}; return backend;
}
namespace items {
bool WirePocket() { return true; }
void ShutdownPocket() {}
Result AddPocket(std::uint16_t id, int *slot) {
    assert(std::this_thread::get_id() == gameThread);
    ++runs; lastId = id;
    if (slot && result == Result::Ok) *slot = 7;
    return result;
}
bool WireHidden() { return true; }
void PollHidden() {}
bool HiddenIconsSettled() { return iconsSettled; }
bool HiddenIconsAvailable() { return iconsAvailable; }
void ShutdownHidden() { mode = HiddenMode::Hide; }
Result SetHidden(HiddenMode next) { assert(std::this_thread::get_id() == gameThread); mode = next; return Result::Ok; }
}
namespace romfs {
core::files::Buffer ReadAll(const char *path, std::size_t) {
    assert(std::strcmp(path, "Script/Str/STR_Item_name.umsbt") == 0);
    core::files::Buffer buffer{std::unique_ptr<std::uint8_t[]>(new std::uint8_t[100]{}), 100};
    auto *b = buffer.data.get();
    auto put = [b](unsigned at, unsigned value, unsigned n = 4) {
        for (unsigned i = 0; i < n; ++i) b[at + i] = value >> (i * 8);
    };
    put(0, 16); put(4, 84);
    std::memcpy(b + 16, "MsgStdBn", 8); put(24, 0xFEFF, 2); b[28] = 1; put(30, 1, 2);
    std::memcpy(b + 48, "TXT2", 4); put(52, 12); put(64, 1); put(68, 8); put(72, u'花', 2);
    return buffer;
}
}
}
int main() {
    using namespace gohan;
    gameThread = std::this_thread::get_id();
    menu::Engine engine(menu::kMenuItems, menu::kMenuItemCount);
    const auto id = [](menu::MenuId value) { return static_cast<menu::u16>(value); };
    for (auto bindings : {features::pocket_items::Bindings(), features::hidden_items::Bindings(), features::drop_item::Bindings()})
        assert(engine.BindAll(bindings.data(), bindings.size()));
    features::hidden_items::Bindings()[0].setting.applied(1);
    menu::Notice unsupported;
    assert(menu::TakeNotice(unsupported) && unsupported.red && mode == game::items::HiddenMode::Hide);
    for (auto *feature : {&features::pocket_items::Feature(), &features::hidden_items::Feature(), &features::drop_item::Feature()})
        assert(feature->Wire());
    const auto pocket = id(menu::MenuId::ItemsPocket), drop = id(menu::MenuId::ItemsDropItem), hidden = id(menu::MenuId::ItemsHidden);
    assert(engine.Def(pocket).behavior == menu::Behavior::Trigger && engine.Def(pocket).input == menu::InputKind::Hex);
    assert(engine.Def(pocket).def == 0 && engine.Def(pocket).max == 0x7FFF);
    assert(engine.Def(drop).def == 0xFFFF && engine.Def(drop).max == 0xFFFF);
    menu::s32 setting = 0;
    menu::SetSettingsEngine(&engine);
    assert(menu::ReadSetting(drop, setting) && setting == 0xFFFF);
    assert(engine.SetValue(drop, 0x2000) && menu::ReadSetting(drop, setting) && setting == 0xFFFF);
    assert(engine.Commit(drop, 1) && menu::ReadSetting(drop, setting) && setting == 0x2000);
    // マップエディターのスポイトの書き込み: 通知を出さず、固定していれば固定値も変わって保存に入る（メニューで変えた時と同じ）。
    {
        menu::Notice extra;
        while (menu::TakeNotice(extra)) {}
        assert(menu::WriteSetting(drop, 0x1234) && menu::ReadSetting(drop, setting) && setting == 0x1234);
        assert(!menu::TakeNotice(extra));
        assert(engine.SetFixed(drop, true, 1));
        while (menu::TakeNotice(extra)) {}
        const auto before = engine.Revision();
        assert(menu::WriteSetting(drop, 0x0567) && engine.Revision() != before && !menu::TakeNotice(extra));
        menu::persist::Saved saved;
        engine.Capture(saved);
        bool found = false;
        for (std::size_t i = 0; i < saved.count; ++i)
            if (saved.records[i].item == drop) found = (saved.records[i].fields & menu::persist::kValue) && saved.records[i].value == 0x0567;
        assert(found);
        assert(engine.SetFixed(drop, false, 1) && menu::WriteSetting(drop, 0x2000));
        while (menu::TakeNotice(extra)) {}
    }
    // フラグの指定なしと明示0は別。スポイトとメニューの値変更は同じ設定経路を通る。
    {
        const auto flag = id(menu::MenuId::ItemsDropFlags);
        static menu::s32 applied = 0x10000;
        constexpr auto binding = GOHAN_ITEM(menu::MenuId::ItemsDropFlags, menu::SettingValue{.applied = [](menu::s32 value) { applied = value; }});
        assert(engine.Bind(binding));
        assert(engine.Def(flag).def == 0x10000 && engine.Def(flag).min == 0 && engine.Def(flag).max == 0x10000);
        assert(menu::ReadSetting(flag, setting) && setting == 0x10000);
        assert(engine.SetValue(flag, 0x8000));
        engine.Discard(flag);
        assert(menu::ReadSetting(flag, setting) && setting == 0x10000 && applied == 0x10000);
        assert(engine.SetValue(flag, 0) && engine.Commit(flag, 1) && applied == 0);
        assert(menu::WriteSetting(flag, 0x8000) && applied == 0x8000);
        assert(!menu::WriteSetting(flag, 0x10001) && applied == 0x8000);
        assert(menu::ReadSetting(drop, setting) && setting == 0x2000);
        assert(engine.SetFixed(flag, true, 1));
        assert(menu::WriteSetting(flag, 0xFFFF) && applied == 0xFFFF);
        menu::persist::Saved saved;
        engine.Capture(saved);
        menu::Engine restored(menu::kMenuItems, menu::kMenuItemCount);
        assert(restored.Bind(binding));
        applied = 0x10000;
        restored.Restore(saved);
        assert(restored.ReadSetting(flag, setting) && setting == 0xFFFF && applied == 0xFFFF);
        assert(engine.SetFixed(flag, false, 1));
        assert(menu::WriteSetting(flag, 0x10000) && applied == 0x10000);
        menu::Notice extra;
        while (menu::TakeNotice(extra)) {}
    }
    // 足元指定の単発項目。実行した時だけ今の床の値を読んで、設定に ID とフラグを入れる。
    {
        const auto pick = id(menu::MenuId::ItemsDropPickFeet), flag = id(menu::MenuId::ItemsDropFlags);
        assert(engine.Def(pick).behavior == menu::Behavior::Trigger &&
            engine.Def(pick).control == menu::Control::Action && engine.Def(pick).input == menu::InputKind::None);
        assert(feetReads == 0);
        engine.Open(20);
        auto check = [&](std::uint32_t raw, bool readable, menu::s32 expectedId, menu::s32 expectedFlags, bool red) {
            feetValue = raw;
            feetReady = readable;
            const auto before = feetReads;
            engine.Activate(pick, 21);
            assert(feetReads == before + 1 && feetValue == raw);
            assert(menu::ReadSetting(drop, setting) && setting == expectedId);
            assert(menu::ReadSetting(flag, setting) && setting == expectedFlags);
            menu::Notice notice;
            assert(menu::TakeNotice(notice) && notice.red == red && !menu::TakeNotice(notice));
        };
        check(0x80002000u, true, 0x2000, 0x8000, false); // 埋めた品
        check(0x00002001u, true, 0x2001, 0, false); // 位置が変わり、明示 0 になる
        check(0xFFFFA002u, true, 0x2002, 0xFFFF, false); // ID の上位の印と flags の全ビットを区別
        check(0x00000000u, true, 0, 0, false); // ID 0 は空ではない
        check(0x80007FFEu, true, 0, 0, true); // 空
        check(0xFFFFFFFFu, true, 0, 0, true); // 未設定
        check(0x80002000u, false, 0, 0, true); // 取れない場面
        assert(engine.RequestClose(22));
        // ID の設定だけ拒まれる場合も flags は元の指定なしに戻る。
        std::vector<menu::ItemDef> limited(menu::kMenuItems, menu::kMenuItems + menu::kMenuItemCount);
        limited[drop].def = 0x2000;
        limited[drop].max = 0x2000;
        menu::Engine rejected(limited.data(), limited.size());
        const auto bindings = features::drop_item::Bindings();
        assert(rejected.BindAll(bindings.data(), bindings.size()));
        menu::SetSettingsEngine(&rejected);
        rejected.Open(20);
        feetReady = true;
        feetValue = 0x80002001u;
        rejected.Activate(pick, 21);
        assert(menu::ReadSetting(drop, setting) && setting == 0x2000);
        assert(menu::ReadSetting(flag, setting) && setting == 0x10000);
        menu::Notice notice;
        assert(menu::TakeNotice(notice) && notice.red && !menu::TakeNotice(notice));
        menu::SetSettingsEngine(&engine);
        assert(menu::WriteSetting(drop, 0x2000) && menu::WriteSetting(flag, 0x10000));
    }
    assert(!menu::ReadSetting(pocket, setting));
    for (int next : {1, 2, 0}) {
        if (next == 1) {
            std::thread restore([&] { assert(engine.SetValue(hidden, next) && engine.Commit(hidden, 1)); });
            restore.join();
        } else assert(engine.SetValue(hidden, next) && engine.Commit(hidden, 1));
        assert(mode != static_cast<game::items::HiddenMode>(next));
        core::frame::Dispatch();
        assert(mode == static_cast<game::items::HiddenMode>(next));
        if (next == 2) {
            menu::Notice missing;
            assert(!menu::TakeNotice(missing));
            iconsSettled = true;
            core::frame::Dispatch();
            assert(menu::TakeNotice(missing) && missing.red && std::strstr(missing.message, "アイコンが無い（名前だけ）"));
            core::frame::Dispatch();
            assert(!menu::TakeNotice(missing));
        }
    }
    engine.Open(1);
    assert(engine.Select(id(menu::MenuId::Items))); engine.Press(menu::key::A, 2);
    assert(engine.Select(pocket)); engine.Press(menu::key::A, 3);
    assert(engine.Ui().kind == menu::UiKind::TriggerInput);
    engine.SubmitUi(0x2000, 4);
    assert(runs == 1 && lastId == 0x2000); // 完了待ちを挟まず、その場でゲームの関数を呼ぶ。
    engine.Press(menu::key::A, 5); engine.SubmitUi(0x2000, 6);
    assert(runs == 2);
    // 読み込み中は名前を変えない。完了はゲームのスレッドで受け取る。
    assert(!game::items::SharedNames().CustomName(0x2000));
    std::thread worker([] { while (core::jobs::Global().WorkOne()) {} }); worker.join();
    core::jobs::Global().Deliver(); game::items::SharedNames().Poll();
    assert(game::items::SharedNames().Settled());
    core::frame::Dispatch();
    menu::Notice notice;
    assert(menu::TakeNotice(notice) && !std::strcmp(notice.message, "0x2000 花 をスロット 7 に入れました") && !notice.red);
    core::frame::Dispatch();
    assert(menu::TakeNotice(notice) && std::strstr(notice.message, "0x2000 花"));
    bool failed = false;
    engine.SetNoticeSink({[](void *p, const menu::Notice &notice) { *static_cast<bool *>(p) = notice.red; }, &failed});
    result = game::Result::NotReady;
    engine.Press(menu::key::A, 7); engine.SubmitUi(5, 8);
    // 理由は機能が 1 回だけ知らせる（メニューの一般の失敗の文を重ねない）。
    assert(runs == 3 && !failed);
    assert(menu::TakeNotice(notice) && notice.red && !std::strcmp(notice.message, "0x0005: プレイヤーのデータを読めません"));
    result = game::Result::Failed;
    engine.Press(menu::key::A, 9); engine.SubmitUi(6, 10);
    // 受け渡しの 1 枠が埋まっている間の知らせは、空いてから出す。
    engine.Press(menu::key::A, 11); engine.SubmitUi(0x7FFE, 12);
    assert(menu::TakeNotice(notice) && notice.red && !std::strcmp(notice.message, "0x0006: 持ち物に空きがありません"));
    core::frame::Dispatch();
    assert(menu::TakeNotice(notice) && notice.red && !std::strcmp(notice.message, "0x7FFE: 空のアイテム（0x7FFE）は入れられません"));
    core::frame::Dispatch(); assert(!menu::TakeNotice(notice) && !failed);
    features::hidden_items::Feature().Shutdown();
    assert(mode == game::items::HiddenMode::Hide);
    features::pocket_items::Feature().Shutdown(); features::drop_item::Feature().Shutdown();
    game::items::SharedNames().Shutdown(); menu::SetSettingsEngine(nullptr);
    assert(!menu::ReadSetting(drop, setting));
    core::frame::Global().Reset();
}
