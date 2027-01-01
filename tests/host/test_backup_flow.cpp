// 保存と復元の流れ。SD は本物のファイル、ゲーム・一覧・確認の窓は代役。
#include "core/files.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/jobs.hpp"
#include "features/backup/backup.hpp"
#include "features/backup/store.hpp"
#include "game/backup_native.hpp"
#include "game/bottom_screen.hpp"
#include "game/reaction_exit.hpp"
#include "game/save_archive.hpp"
#include "menu/engine.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "ui/native_panels.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>

using namespace gohan;
namespace guard = game::save_unlock;
namespace data = game::backup;
namespace panels = ui::native_panels;
using native_state_t = game::backup::Writing;
namespace {
std::vector<std::uint8_t> garden(data::GardenBytes);
guard::Owner person;
guard::Refusal refusal = guard::Refusal::None;
std::uint8_t friends = 1;
native_state_t writing = native_state_t::Busy;
bool idle = true, red = false, asked = false;
unsigned restores = 0;
std::string message;
void (*answer)(bool) = nullptr;
std::uint16_t buttons = 0;
std::uint8_t *At(std::uint32_t offset) { return garden.data() + data::FirstResident + offset; }
void Frame() {
    core::frame::Dispatch();
    if (panels::Catalog().leaving) panels::Catalog().used = panels::Catalog().leaving = false;
}
template <class Done> void Until(Done done) {
    for (int i = 0; i < 3000 && !done(); ++i) { Frame(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    assert(done());
}
menu::Result Press(menu::MenuId id) {
    message.clear();
    for (const auto &b : features::backup::Bindings()) if (b.item == menu::u16(id)) return b.trigger.run();
    assert(false);
    return menu::Result::Failed;
}
bool Listing(const char *first) { auto &c = panels::Catalog(); return c.used && !c.rows.empty() && c.rows[0].text.starts_with(first); }
void Pick(int row) { panels::Catalog().decision = row; Frame(); }
} // namespace
namespace gohan::game {
BottomScreenSnapshot ReadBottomScreen() { BottomScreenSnapshot s; s.field_ready = !panels::Catalog().used; return s; }
namespace reaction_exit { State Close(Session &) { return State::Clear; } }
namespace save_unlock {
bool VerifyOwner() { return true; }
Owner Current(Phase, Refusal *why) { if (why) *why = refusal; return refusal == Refusal::None ? person : Owner{}; }
}
namespace backup {
bool LiveSource::Read(std::uint32_t at, void *out, std::uint32_t n) {
    assert(garden_ == person.garden);
    if (at > garden.size() || n > garden.size() - at) return false;
    std::memcpy(out, garden.data() + at, n);
    return true;
}
bool Wire() { return true; }
bool SaveIdle() { return idle; }
bool ReadFriends(const save_unlock::Owner &owner, Bytes &payload) { payload = FriendPayload(owner.playerId, owner.townId, Bytes(FriendBytes, friends)); return true; }
bool SumFriends(const save_unlock::Owner &, std::uint32_t &sum) { sum = friends; return true; }
Result CheckFriends(const save_unlock::Owner &owner, const Bytes &payload) { return FriendOwned(payload, owner.playerId, owner.townId) ? Result::Ok : Result::Unsupported; }
Result StartFriends(const save_unlock::Owner &, const Bytes &payload, save_unlock::Refusal &) {
    friends = payload.back(); writing = Writing::Busy;
    return Result::Ok;
}
Writing StepFriends() { return writing; }
Result Restore(const save_unlock::Owner &owner, Kind kind, unsigned index, const Bytes &payload, save_unlock::Refusal &why) {
    why = refusal;
    if (refusal != save_unlock::Refusal::None) return Result::NotReady;
    LiveSource live(owner);
    std::array<std::uint8_t, 4> scratch;
    std::vector<Edit> edits;
    assert(Plan(live, kind, owner.slot, index, payload, scratch, edits));
    for (const auto &e : edits) std::memcpy(garden.data() + e.offset, e.data.data(), e.data.size());
    ++restores;
    return Result::Ok;
}
}
namespace save_archive {
std::uint32_t UniqueId() { return 0xFFFFE; }
unsigned steps = 0;
extern bool opened;
End Begin(const std::string &folder) { steps = 0; opened = std::filesystem::is_directory(folder); return opened ? End::Busy : End::Write; }
bool opened = false;
End Step(core::Signal &stop) { const auto end = stop.Get() ? End::Interrupted : ++steps < 5 ? End::Busy : End::Ok; opened = end == End::Busy; return end; }
void Close() { opened = false; }
}
}
namespace gohan::ui {
namespace bottom_screen_lease { LeaseStatus Status() { LeaseStatus s; s.restored = s.drained = true; s.requested = panels::Catalog().used; return s; } }
namespace input { Snapshot Read() { Snapshot s{}; s.buttons = buttons; return s; } }
}
namespace gohan::menu {
bool PostText(const char *, const char *text, bool r) { message = text; red = r; return true; }
bool Ask(const Question &q) { asked = true; answer = q.answer; return true; }
void CancelAskFor(void (*)(bool)) { answer = nullptr; }
}
int main() {
    const auto away = std::filesystem::temp_directory_path() / "gohan_backup_flow_test";
    std::filesystem::remove_all(away);
    features::backup::testRoot = away.generic_string();

    person = {1, 2, 3, 4, 5, 0, 6, 7};
    At(data::IdentityAt)[0] = 6; At(data::IdentityAt)[22] = 7;
    At(0x55DC)[192] = 2;
    assert(core::jobs::JobsFeature().Wire() && features::backup::Feature().Wire());
    Frame();
    using menu::MenuId;
    using menu::Result;

    // 断る理由は、始める前に出す。
    refusal = guard::Refusal::Online;
    assert(Press(MenuId::BackupBadgeSave) == Result::Told && red);
    refusal = guard::Refusal::None;
    // 無い物の復元と、無い写真の保存。
    assert(Press(MenuId::BackupPhotoSave) == Result::Ok);
    Until([] { return !message.empty(); });
    assert(red);
    assert(Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return !message.empty(); });
    assert(red && message == "バックアップがありません");
    Until([] { return !panels::Catalog().used; });

    // 保存して、変えて、戻す。戻す前の値は控えに残る。
    assert(Press(MenuId::BackupBadgeSave) == Result::Ok);
    Until([] { return !message.empty(); });
    assert(!red);
    At(0x55DC)[192] = 3;
    assert(Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    assert(panels::Catalog().rows.size() == 1);
    Pick(0);
    Until([] { return asked; });
    assert(!restores && At(0x55DC)[192] == 3);
    asked = false; answer(false); Frame();
    assert(!restores && Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    Pick(0);
    Until([] { return asked; });
    asked = false; answer(true);
    Until([] { return restores == 1; });
    assert(!red && At(0x55DC)[192] == 2);

    // 控えからも戻せる。B でやめられる。
    assert(Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    assert(panels::Catalog().rows.size() == 2 && panels::Catalog().rows[1].text.starts_with("復元前"));
    buttons = ui::input::button::B; Frame(); buttons = 0;
    Until([] { return !panels::Catalog().used; });
    assert(Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    Pick(1);
    Until([] { return asked; });
    // 確認の間に人が替わったら、書かない。
    asked = false; person.playerId = 9; Frame();
    assert(red && restores == 1 && At(0x55DC)[192] == 2);
    person.playerId = 6;
    Until([] { return !panels::Catalog().used; });

    // 控えてから書くまでに今の値が変わったら、上書きしない。終わるまでゲームの操作は止める。
    assert(Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    Pick(0);
    Until([] { return asked; });
    asked = false; answer(true); Frame();
    core::input_block::Effective held;
    std::uint32_t serial = 0;
    core::input_block::Global().Read(held, serial);
    assert(held.block & core::input_block::part::A);
    At(0x55DC)[193] = 1; message.clear();
    Until([] { return !message.empty(); });
    assert(red && restores == 1 && At(0x55DC)[193] == 1);
    At(0x55DC)[193] = 0;

    // 掲示板の 1 件: 保存する記事を選び、空いた所へ戻す。空には控えを作らない。
    auto *posts = garden.data() + 0x6E2B8;
    posts[data::PostBytes * 3 + 36] = 'x'; posts[data::PostBytes * 3 + 0x1AA] = 1;
    assert(Press(MenuId::BackupBoardSave) == Result::Ok);
    Until([] { return Listing("4 x"); });
    Pick(0);
    Until([] { return !message.empty(); });
    assert(!red && Press(MenuId::BackupBoardLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    Pick(0);
    Until([] { return Listing("1 "); });
    assert(panels::Catalog().rows.size() == data::PostCount);
    Pick(0);
    Until([] { return asked; });
    asked = false; answer(true);
    Until([] { return restores == 2; });
    assert(posts[36] == 'x' && posts[0x1AA] == 1 && !std::filesystem::exists(away / "post" / "before"));

    // ベストフレンド: ゲームが書き終わるまで待つ。その間は、ゲームがセーブ中でもやめない。
    assert(Press(MenuId::BackupFriendSave) == Result::Ok);
    Until([] { return !message.empty(); });
    friends = 2;
    assert(!red && Press(MenuId::BackupFriendLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    Pick(0);
    Until([] { return asked; });
    asked = false; answer(true); message.clear();
    Until([] { return friends == 1; });
    refusal = guard::Refusal::Saving;
    for (int i = 0; i < 20; ++i) Frame();
    assert(message.empty() && Press(MenuId::BackupFriendLoad) == Result::Busy);
    writing = native_state_t::Done; Frame();
    refusal = guard::Refusal::None;
    assert(!red && !message.empty());
    // 別の人の物は、書く前に断る。
    person.playerId = 9;
    message.clear();
    assert(Press(MenuId::BackupFriendLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    const auto kept = std::distance(std::filesystem::directory_iterator(away / "friend" / "before"), {});
    Pick(0);
    Until([] { return !message.empty(); });
    assert(red && !asked && message == "別のプレイヤーのバックアップです"); // 控えも作らない
    assert(std::distance(std::filesystem::directory_iterator(away / "friend" / "before"), {}) == kept);
    person.playerId = 6;

    // 途中で別の一覧に替えられたら、やめる。
    assert(Press(MenuId::BackupBadgeLoad) == Result::Ok);
    Until([] { return Listing("20"); });
    ++panels::Catalog().generation; Frame();
    assert(red && panels::Catalog().used && !panels::Catalog().leaving);
    panels::Catalog().used = false;

    // 全て: Checkpoint のフォルダが無ければ、作らずに知らせる。
    assert(Press(MenuId::BackupAll) == Result::Told);
    message.clear();
    Until([] { return !message.empty(); });
    assert(red && message.find("Checkpoint") != std::string::npos);

    // あれば、全部そろってから Checkpoint の場所に現れる。途中でゲームのセーブが始まったら、何も残さない。
    const auto saves = away / "saves" / "0xFFFFE game";
    std::filesystem::create_directories(saves);
    idle = false;
    assert(Press(MenuId::BackupAll) == Result::Told);
    Frame(); message.clear();
    Until([] { return !message.empty(); });
    assert(red && std::filesystem::is_empty(saves) && !std::filesystem::exists(away / "unfinished"));
    idle = true;
    assert(Press(MenuId::BackupAll) == Result::Told && Press(MenuId::BackupAll) == Result::Busy);
    Until([] { return message.starts_with("Checkpointに"); });
    assert(!red && std::distance(std::filesystem::directory_iterator(saves), {}) == 1);

    // 途中で終了しても、セーブデータを開いたままにしない。
    assert(Press(MenuId::BackupAll) == Result::Told);
    Until([] { return game::save_archive::opened; });
    features::backup::StopForExit();
    core::jobs::StopForExit();
    features::backup::ReleaseForExit();
    assert(!game::save_archive::opened);

    features::backup::Feature().Shutdown();
    core::jobs::JobsFeature().Shutdown();
    std::filesystem::remove_all(away);
    std::puts("backup flow: ok");
}
