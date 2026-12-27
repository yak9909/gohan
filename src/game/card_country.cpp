#include "game/card_country.hpp"

#ifdef __arm__
#include "game/card_lifecycle.hpp"
#include "game/catalog_content.hpp"
#include "game/clock.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "core/utf.hpp"
#include <CTRPluginFramework.hpp>
#include <3ds.h>
#include <array>
#include <cstring>
#include <new>

namespace gohan::game::card::country {
namespace {
using namespace generated;
using Address = std::uintptr_t;
constexpr Address CountryName = 0x001B9DF8, CountryMap = 0x00854E60;
constexpr Address SaveThread = 0x00956360, SaveIoOffset = 0x0094B498, SaveIoSize = 0x0094B49C;
constexpr unsigned LocationOffset = 0x55D2, IdOffset = 21926;
static_assert(LocationOffset + sizeof(Location) <= sizeof(AcnlPlayerSave));
constexpr CodeCheck Checks[] = {
    {CountryName, 32, 0x3ED5ED25}, {CountryMap, 186, 0xA3125E59},
    {0x00854F1C, 2360, 0xCF6C786C},
    {script_WordFix38_Ctor_addr, 32, 0x4A6DBB59},
    {Save_GetCurrentPlayer_addr, 32, 0x1DE4E47E}, {vc_PLAYER_2_PPOFFSET_addr, 32, 0xCDCFADBB},
};
enum class Stage { Idle, Build, Show, Leave, Retire };
struct Session {
    Address owner = 0, garden = 0, manager = 0;
    switch_watch::Sample stamp{};
    std::array<std::uint8_t, 22> person{};
    Location original{};
    std::vector<unsigned> ids;
    CatalogContent *list = nullptr;
    NativeTouch touch;
    unsigned wait = 0, initial = 0, repeat = 0;
    std::uint32_t previous = 0;
    int selected = -1;
    bool placed = false, released = false, aborted = false, failed = false, detached = false;
    Stage stage = Stage::Idle;
};
Session session;
bool ready = false;
core::Signal stopping;
core::input_block::Owner inputOwner;
template<class T> bool Load(Address address, T &value) {
    if (!memory::Readable(address, sizeof(value))) return false;
    std::memcpy(&value, reinterpret_cast<const void *>(address), sizeof(value));
    return true;
}
bool Writable(Address address, unsigned n) {
    MemInfo a; PageInfo p;
    return R_SUCCEEDED(svcQueryMemory(&a, &p, address)) && a.state != MEMSTATE_FREE &&
           (a.perm & MEMPERM_READ) && (a.perm & MEMPERM_WRITE) && address >= a.base_addr &&
           address - a.base_addr <= a.size && n <= a.size - (address - a.base_addr);
}
bool Own(Address owner, Address &garden) {
    unsigned thread = 0, offset = 0, size = 0;
    if (!owner || !memory::IsHeapPointer(owner) || !clock::Offline() ||
        !Load(SaveThread, thread) || !Load(SaveIoOffset, offset) || !Load(SaveIoSize, size) ||
        thread || offset || size || !Load(g_GardenSaveBasePtr_addr, garden) || !memory::IsHeapPointer(garden)) return false;
    const auto slot = reinterpret_cast<vc_PLAYER_2_PPOFFSET_t>(vc_PLAYER_2_PPOFFSET_addr)(4);
    return slot < 4 && owner == garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave) &&
        reinterpret_cast<Address>(player::LocalSave()) == owner &&
        reinterpret_cast<Address>(reinterpret_cast<Save_GetCurrentPlayer_t>(Save_GetCurrentPlayer_addr)()) == owner &&
        Writable(owner + LocationOffset, sizeof(Location));
}
bool Context(switch_watch::Sample &s) {
    return switch_watch::Read(s) && s[switch_watch::NextRoom] == 0xA5 && s[switch_watch::Requested] == 0xFFFF &&
        s[switch_watch::Scene] && s[switch_watch::Actor] && !s[switch_watch::FirstBackup] &&
        !s[switch_watch::FirstBackup + 1] && !s[switch_watch::FirstBackup + 2];
}
bool EmptyMenu() {
    Address mgr = 0, keyboard = 0;
    return clock::MenuIdle() && Load(g_BsMenuMgr_addr, mgr) && mgr == session.manager &&
           Load(g_BsSkb_addr, keyboard) && !keyboard;
}
bool OwnStill() {
    Address garden = 0;
    switch_watch::Sample now{};
    std::array<std::uint8_t, 22> person{};
    // 識別子、セーブ枠、部屋・場面・actorを毎回照合。選択中の他変更も上書きしない。
    return Own(session.owner, garden) && garden == session.garden && Context(now) &&
           now[switch_watch::Room] == session.stamp[switch_watch::Room] &&
           now[switch_watch::Scene] == session.stamp[switch_watch::Scene] &&
           now[switch_watch::Actor] == session.stamp[switch_watch::Actor] &&
           now[7] == session.stamp[7] && now[8] == session.stamp[8] &&
           Load(session.owner + IdOffset, person) && person == session.person;
}
bool Name(unsigned id, std::string &out) {
    alignas(8) ScriptWordFix38 word{};
    reinterpret_cast<script_WordFix38_Ctor_t>(script_WordFix38_Ctor_addr)(&word);
    if (!reinterpret_cast<int (*)(ScriptWordFix38 *, unsigned)>(CountryName)(&word, id) ||
        word.buffer != word.text || word.capacity != 38) return false;
    unsigned n = 0;
    while (n < 38 && word.text[n] >= 0x20) ++n;
    if (!n || n == 38 || word.text[n]) return false;
    std::array<char, 153> text{};
    const auto result = core::ToUtf8({reinterpret_cast<const char16_t *>(word.text), n}, text.data(), text.size());
    if (!result.valid || result.truncated) return false;
    out.assign(text.data(), result.written);
    return !out.empty();
}
bool Rows(std::vector<CatalogRow> &rows) {
    Address message = 0;
    if (!Load(vc_DATAPOINTER_addr, message) || !memory::IsHeapPointer(message)) return false;
    for (unsigned id = 0; id < 186; ++id) {
        std::int8_t index = -1;
        if (!Load(CountryMap + id, index) || (index >= 0) != ValidCountry(id)) return false;
        if (index < 0) continue;
        std::string text;
        if (!Name(id, text)) return false;
        if (id == session.original.country) session.initial = unsigned(rows.size());
        session.ids.push_back(id);
        rows.push_back({std::move(text), {}, {}, 0});
    }
    return rows.size() == 118;
}
bool SetBlock(bool value) {
    const auto r = core::input_block::Global().Set(inputOwner, {value ? core::input_block::group::Everything : 0u, 0});
    return r == core::input_block::Result::Ok || r == core::input_block::Result::Unchanged;
}
void Retire() {
    if (session.list && !session.detached) { session.list->Detach(); session.detached = true; }
    session.stage = Stage::Retire;
    session.wait = 0;
}
PollResult Finish() {
    if (!SetBlock(false)) return PollResult::Pending;
    bool success = !session.failed;
    if (!session.aborted && session.selected >= 0 && unsigned(session.selected) < session.ids.size()) {
        Location value{};
        const bool owns = !stopping.Get() && EditingEnabled() && OwnStill() && EmptyMenu();
        success = Load(session.owner + LocationOffset, value) && Update(value, session.original, session.ids[session.selected], true, owns);
        if (success && !stopping.Get() && EditingEnabled() && OwnStill() && EmptyMenu()) {
            if (value != session.original) std::memcpy(reinterpret_cast<void *>(session.owner + LocationOffset), &value, sizeof(value));
            Location after{};
            success = Load(session.owner + LocationOffset, after) && after == value;
        } else success = false;
    }
    session = {};
    return success ? PollResult::Finished : PollResult::Failed;
}
}
bool Wire() {
    stopping.Set(false);
    if (!VerifyNative(Checks)) return false;
    ready = core::input_block::Global().Acquire("passport country", inputOwner) == core::input_block::Result::Ok;
    return ready;
}
bool Busy() { return session.stage != Stage::Idle; }
bool CanBegin(Address owner) {
    Address garden = 0;
    return ready && !stopping.Get() && EditingEnabled() && !Busy() && CatalogContent::Available() && Own(owner, garden);
}
bool Begin(Address owner) {
    if (!CanBegin(owner) || !clock::MenuIdle()) return false;
    session = {};
    session.owner = owner;
    if (!Own(owner, session.garden) || !Context(session.stamp) ||
        !Load(g_BsMenuMgr_addr, session.manager) || !session.manager ||
        !Load(owner + IdOffset, session.person) || !Load(owner + LocationOffset, session.original) || !EmptyMenu()) {
        session = {}; return false;
    }
    std::vector<CatalogRow> rows;
    if (!Rows(rows) || !SetBlock(true)) { session = {}; return false; }
    session.list = new (std::nothrow) CatalogContent;
    if (session.list) session.list->SetSynchronousArc(true);
    if (!session.list || !session.list->Set(std::move(rows), {}, false)) {
        delete session.list; session.list = nullptr;
        session.failed = true; session.stage = Stage::Retire; return true;
    }
    session.stage = Stage::Build;
    session.previous = CTRPluginFramework::Controller::GetKeysDown(true);
    return true;
}
void Abort() {
    if (!Busy()) return;
    session.aborted = true;
    session.selected = -1;
}
PollResult Step() {
    if (!Busy()) return PollResult::Failed;
    const bool valid = OwnStill() && EmptyMenu();
    if (stopping.Get() || !EditingEnabled() || !valid) Abort();
    if (session.stage == Stage::Retire) {
        if (session.list) {
            if (++session.wait < 3) return PollResult::Pending;
            session.list->Reset();
            delete session.list;
            session.list = nullptr;
        }
        return Finish();
    }
    if (!valid) { Retire(); return PollResult::Pending; }
    auto &list = *session.list;
    if (session.stage == Stage::Build) {
        if (++session.wait > 300) { session.failed = true; Retire(); return PollResult::Pending; }
        const auto status = list.Build();
        if (status == PanelBuild::Pending) return PollResult::Pending;
        if (status == PanelBuild::Failed || session.aborted) {
            session.failed = status == PanelBuild::Failed; Retire(); return PollResult::Pending;
        }
        list.Show(true); session.stage = Stage::Show;
    }
    using CTRPluginFramework::Key;
    const auto keys = CTRPluginFramework::Controller::GetKeysDown(true);
    const auto pressed = keys & ~session.previous;
    session.previous = keys;
    const bool touching = CTRPluginFramework::Touch::IsDown();
    if (!touching) session.released = true;
    const auto point = CTRPluginFramework::Touch::GetPosition();
    session.touch.Step(point.x, point.y, touching && session.released && session.stage == Stage::Show && !session.aborted && session.placed);
    list.Input(session.touch);
    if (session.stage == Stage::Show) {
        if (!session.placed && !list.InputLocked()) {
            list.Place(int(session.initial)); list.TakeDecision(); session.placed = true;
        }
        if (pressed & Key::B) Abort();
        if (!session.aborted && session.placed && !list.InputLocked()) {
            const auto picked = list.TakeDecision();
            if (picked >= 0) session.selected = picked;
            const auto direction = keys & (Key::DPadUp | Key::DPadDown);
            if (!direction) session.repeat = 0;
            else if (++session.repeat == 1 || (session.repeat > 18 && session.repeat % 4 == 0))
                list.Select(list.Selected() + (direction == Key::DPadUp ? -1 : direction == Key::DPadDown ? 1 : 0));
            if (pressed & Key::A) session.selected = list.Confirm();
        }
        if (session.aborted || session.selected >= 0) {
            list.Show(false); session.stage = Stage::Leave; session.wait = 0;
        }
    }
    list.Update();
    if (session.stage == Stage::Leave && (list.Finished() || ++session.wait > 300)) Retire();
    else list.Draw();
    return PollResult::Pending;
}
void RequestShutdown() { stopping.Set(); }
void Shutdown() {
    RequestShutdown();
    if (session.list) {
        // ゲーム停止済み。GPUの参照消滅を待てないため描画と仮想表のみ切り離す。
        session.list->AbandonStopped();
        session.list = nullptr;
    }
    session = {};
    for (unsigned n = 0; ready && n < 32; ++n) {
        if (core::input_block::Global().Release(inputOwner) == core::input_block::Result::Ok) break;
    }
    ready = false;
}
} // namespace gohan::game::card::country
#else
namespace gohan::game::card::country {
bool Wire() { return false; }
void RequestShutdown() {}
void Shutdown() {}
bool CanBegin(std::uintptr_t) { return false; }
bool Begin(std::uintptr_t) { return false; }
bool Busy() { return false; }
PollResult Step() { return PollResult::Failed; }
void Abort() {}
} // namespace gohan::game::card::country
#endif