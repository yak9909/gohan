#include "features/chat/chat_commands.hpp"
#include "features/chat/command_parser.hpp"
#include "game/chat.hpp"
#include "game/cheats.hpp"
#include "game/clock.hpp"
#include "game/hook_batch.hpp"
#include "game/item_names.hpp"
#include "game/pocket_items.hpp"
#include "core/frame.hpp"
#include "core/input_block.hpp"
#include "core/signal.hpp"
#include "menu/notice.hpp"
#include "menu_ids.hpp"
#include "ui/input/buttons.hpp"
#include "ui/native_panel_input.hpp"
#include "ui/native_panels.hpp"
#include "ui/native_screen.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

// 「チャットコマンド」が有効の間、普通のチャットの入力欄の文字をコマンドとして実行する。
// 受け取りはキーボードのフック（送信・ホットキー）、実行は毎フレームの処理。どちらもゲームのスレッド。
namespace gohan::features::chat {
namespace {
namespace block = core::input_block;
using ui::native_panels::Catalog;
constexpr const char *Title = "チャットコマンド";
constexpr const char *BusyText = "前のコマンドを処理中です。";
constexpr const char *ScreenText = "画面が変わったか、操作できない状態です。";
constexpr const char *RangeText = "日時が範囲外か、通信中のため変更できません。日付は2012年から2050年です。";
constexpr const char *FormatText = "コマンドの書式が違います。listで一覧を開けます。";
constexpr const char *OtherListText = "別のリストを使用中です。";
constexpr const char *NotYetText = "このコマンドはまだ使えません。";
constexpr const char *ClosetNotYetText = "クローゼットの表示はまだ使えません。";
constexpr std::uint32_t ScreenOwner = 1u << 4; // 時刻の窓の間の下画面の持ち主
constexpr unsigned PageItems = 254;           // 旧版の一覧の 256 行から「前の候補」「次の候補」を除いた数
constexpr unsigned SearchStep = 512;          // 名前の検索で 1 フレームに見る件数
constexpr unsigned WaitLimit = 180;           // チャットが閉じ終わるのを待つ上限
constexpr unsigned NamesLimit = 300;          // アイテム名の読み込みを待つ上限
constexpr std::uint16_t HotkeyButtons = 0x3FFF; // ZL〜Start の 14 個

// list の行と、選んだ時に入力欄へ入れる確定している文字。
const char *const CommandRows[] = {
    "list", "time set", "time set day", "time set night", "time set noon", "time set midnight",
    "time set [HH:]mm", "time set [yyyy-]MM-dd", "time add [HH:]mm", "time add [yyyy-]MM-dd",
    "time sub [HH:]mm", "time sub [yyyy-]MM-dd", "<ITEMID>", "<ITEMNAME>",
    "weather clear", "weather rain", "weather cloudy", "hair", "style", "eye", "eyes"};
const char *const CommandInsert[] = {
    "list", "time set", "time set day", "time set night", "time set noon", "time set midnight",
    "time set ", "time set ", "time add ", "time add ", "time sub ", "time sub ", "", "",
    "weather clear", "weather rain", "weather cloudy", "hair", "style", "eye", "eyes"};
static_assert(std::size(CommandRows) == std::size(CommandInsert));

// 項目。hold の項目は有効の間 毎フレーム（メニューのフレームの処理から）呼ばれるので、2 フレーム呼ばれなければ無効。
core::Signal seen;
unsigned missed = 2;
std::uint16_t hotkey = 0; // 呼ばれるのもフックもゲームのスレッド
core::Signal closet;      // 表示が「クローゼット」（起動時の戻しはメインのスレッドから来る）
bool enabled = false, ready = false;

// 受け取った文字（フックで受け、フレームで実行）。
bool incoming = false, busy_error = false, bad_command = false;
char incoming_text[100];
// ホットキー: 押した瞬間に 1 回。全部のボタンを離すまで次を受けず、送信・取消へも渡さない。
bool hotkey_held = false, hotkey_pause = false;
std::uint16_t hotkey_blocked = 0;
// チャットの上の一覧。重ねている間と閉じる途中はキーボードを止める。
enum class ListKind { None, Commands, Names };
ListKind list = ListKind::None;
bool retiring = false, list_pause = false;
std::uint16_t last_keys = 0;
ui::native_panels::InputGate gate;
std::vector<std::uint16_t> matches, row_ids;
unsigned page = 0;
int prev_row = -1, next_row = -1;
// 名前の検索（フレームを分けて進める）。
bool searching = false, normalized_ready = false;
char query[100], normalized[100];
std::size_t search_index = 0;
unsigned search_wait = 0;
// ID の追加で名前の読み込みを待つ間。
bool item_waiting = false;
std::uint16_t item_id = 0;
unsigned item_wait = 0;
// time set: チャットを閉じ終わるのを待ってから時刻の窓を開く。
bool after_close = false;
unsigned wait_frames = 0;
ui::NativeScreen screen(ScreenOwner, {ui::bottom_screen_lease::Acquire, ui::bottom_screen_lease::Release,
                                      ui::bottom_screen_lease::ResourcesReturned});
// 一覧を開け閉めした時に触れていた指を、離すまでゲームへ渡さない。
block::Owner input_owner;
bool touch_capture = false;

void Error(const char *message) { menu::PostText(Title, message, true); }
bool KeyboardPaused() { return list_pause || hotkey_pause; }
std::uint16_t HeldButtons() { return static_cast<std::uint16_t>(ui::input::Read().buttons & HotkeyButtons); }
void Store(const char *text) {
    std::strncpy(incoming_text, text, sizeof(incoming_text) - 1);
    incoming_text[sizeof(incoming_text) - 1] = 0;
    incoming = true;
}

// ---- フック（ゲームのスレッド）----
game::chat::Take Send(const char *text) {
    if (!enabled || Parse(text).kind == Kind::None) return game::chat::Take::NotCommand;
    if (incoming) { busy_error = true; return game::chat::Take::Busy; }
    Store(text);
    return game::chat::Take::Taken;
}
bool IsCommand(const char *text) { return enabled && Parse(text).kind != Kind::None; }
bool HandleHotkey() {
    if (!enabled || ui::native_panels::PanelInput().Blocked() || !game::chat::Open()) {
        hotkey_held = false; hotkey_blocked = 0; hotkey_pause = false;
        return false;
    }
    const auto keys = HeldButtons(), mask = hotkey;
    const bool held = mask != 0 && keys == mask;
    hotkey_blocked &= keys;
    if (held && !hotkey_held && !hotkey_blocked && !list_pause) {
        hotkey_blocked |= mask;
        char text[100];
        if (!game::chat::ReadText(text, sizeof(text)) || Parse(text).kind == Kind::None) bad_command = true;
        else if (incoming) busy_error = true;
        else { Store(text); game::chat::SetText(nullptr); }
    }
    hotkey_held = held;
    // R を先に離しても、残った B を取消として扱わせない。
    hotkey_pause = hotkey_blocked != 0;
    return hotkey_blocked != 0;
}
bool KeyboardWait() {
    const bool hot = HandleHotkey();
    return hot || KeyboardPaused();
}
bool Active() { return enabled; }
const game::chat::CommandClient client{Active, Send, IsCommand};
const game::chat::KeyboardFilter filter{KeyboardWait, KeyboardPaused};

// ---- 一覧 ----
void CloseList() {
    Catalog().Close();
    list = ListKind::None; retiring = true; touch_capture = true;
    searching = false;
    std::vector<std::uint16_t>().swap(matches);
}
ui::lists::Row MakeRow(const char *text, const char *prefix = "") {
    ui::lists::Row row;
    row.text = text; row.prefix = prefix;
    return row;
}
bool ShowRows(std::vector<ui::lists::Row> rows, bool extras) {
    return Catalog().Show(std::move(rows), {}, extras, true, true);
}
bool BeginList(ListKind kind, std::vector<ui::lists::Row> rows, bool extras) {
    if (Catalog().InUse() || !ShowRows(std::move(rows), extras)) { Error(OtherListText); return false; }
    list = kind; retiring = false; list_pause = true; touch_capture = true;
    last_keys = HeldButtons();
    return true;
}
void OpenCommands() {
    std::vector<ui::lists::Row> rows;
    for (const char *text : CommandRows) rows.push_back(MakeRow(text));
    BeginList(ListKind::Commands, std::move(rows), false);
}
void OpenNames(const char *text) {
    if (!BeginList(ListKind::Names, {MakeRow("検索中…")}, false)) return;
    std::strncpy(query, text, sizeof(query) - 1);
    query[sizeof(query) - 1] = 0;
    searching = true; normalized_ready = false; search_index = 0; search_wait = 0;
    matches.clear();
    game::items::SharedNames().Request();
}
void FillPage() {
    auto &names = game::items::SharedNames();
    std::vector<ui::lists::Row> rows;
    row_ids.clear(); prev_row = next_row = -1;
    if (page) { prev_row = int(rows.size()); rows.push_back(MakeRow("前の候補")); row_ids.push_back(0); }
    const std::size_t first = std::size_t(page) * PageItems;
    for (std::size_t i = first; i < matches.size() && i < first + PageItems; ++i) {
        char name[128], id[8];
        if (!names.NameUtf8(matches[i], name, sizeof(name))) continue;
        std::snprintf(id, sizeof(id), "0x%04X", unsigned(matches[i]));
        rows.push_back(MakeRow(name, id));
        row_ids.push_back(matches[i]);
    }
    if (first + PageItems < matches.size()) { next_row = int(rows.size()); rows.push_back(MakeRow("次の候補")); row_ids.push_back(0); }
    if (!ShowRows(std::move(rows), true)) { Error(OtherListText); CloseList(); return; }
    Catalog().Select(0);
}
void StepSearch() {
    if (!searching) return;
    auto &names = game::items::SharedNames();
    if (!names.Settled()) {
        if (++search_wait > NamesLimit) { Error("ゲームのアイテム名を読めません。"); CloseList(); }
        return;
    }
    if (!normalized_ready) {
        if (!names.NormalCount()) { Error("ゲームのアイテム名を読めません。"); CloseList(); return; }
        if (!NormalizeKana(query, normalized, sizeof(normalized)) || !*normalized) {
            Error("かなでアイテム名を入力してください。"); CloseList(); return;
        }
        normalized_ready = true;
    }
    const std::size_t normal = names.NormalCount(), total = normal + names.HiddenCount();
    for (unsigned n = 0; n < SearchStep && search_index < total; ++n, ++search_index) {
        unsigned id;
        if (search_index < normal) id = 0x2000u + unsigned(search_index);
        else if (const auto *entry = names.HiddenAt(search_index - normal)) id = entry->id;
        else continue;
        if (id >= 0x7FFE) continue;
        char kana[128], folded[128];
        if (!names.KanaUtf8(static_cast<std::uint16_t>(id), kana, sizeof(kana))) continue;
        if (!NormalizeKana(kana, folded, sizeof(folded)) || !std::strstr(folded, normalized)) continue;
        matches.push_back(static_cast<std::uint16_t>(id));
    }
    if (search_index < total) return;
    searching = false;
    std::sort(matches.begin(), matches.end());
    matches.erase(std::unique(matches.begin(), matches.end()), matches.end());
    if (matches.empty()) { Error("一致するアイテムがありません。"); CloseList(); return; }
    page = 0;
    FillPage();
}

// ---- 動作 ----
const char *PocketText(game::Result result) {
    switch (result) {
    case game::Result::NotReady: return "プレイヤーのデータを読めません";
    case game::Result::Unsupported: return "対応していない版です";
    default: return "持ち物に空きがありません";
    }
}
void AddItem(std::uint16_t id) {
    char name[128];
    if (!game::items::SharedNames().NameUtf8(id, name, sizeof(name))) { Error("そのアイテムIDは存在しません。"); return; }
    int slot = -1;
    const auto result = game::items::AddPocket(id, &slot);
    if (result != game::Result::Ok) { Error(PocketText(result)); return; }
    char message[180];
    std::snprintf(message, sizeof(message), "%s\nスロット index %d", name, slot);
    menu::PostText("ポケットアイテム", message);
}
void StepItemWait() {
    if (!item_waiting) return;
    auto &names = game::items::SharedNames();
    if (names.Settled()) {
        item_waiting = false;
        if (names.NormalCount()) AddItem(item_id); else Error("アイテム名を読めません。");
    } else if (++item_wait > NamesLimit) {
        item_waiting = false; Error("アイテム名を読めません。");
    }
}
void Replace(const char *text) {
    if (!game::chat::Open()) { Error(ScreenText); return; }
    char16_t wide[33] = {};
    for (std::size_t i = 0; text[i] && i < 32; ++i) wide[i] = static_cast<char16_t>(text[i]);
    game::chat::SetText(wide);
}
game::clock::Date ToGame(const Date &d) {
    return {d.year, d.month, d.day, d.weekday, d.hour, d.minute, d.second, d.millis};
}
Date FromGame(const game::clock::Date &d) {
    Date out;
    out.year = d.year; out.month = d.month; out.day = d.day; out.weekday = d.weekday;
    out.hour = d.hour; out.minute = d.minute; out.second = d.second; out.millis = d.millis;
    return out;
}
void ChangeTime(const Command &command) {
    game::clock::Date now;
    Date target;
    if (!game::clock::Offline() || !game::clock::NormalClockRoom() || !game::clock::Read(now) ||
        !ApplyTime(command, FromGame(now), target)) { Error(RangeText); return; }
    game::clock::Write(ToGame(target));
}
void StepAfterClose() {
    if (!after_close) return;
    if (++wait_frames > WaitLimit) { after_close = false; Error("画面を切り替えられませんでした。"); return; }
    const auto status = ui::bottom_screen_lease::Status();
    if (game::chat::Open() || !game::chat::Retired() || status.stage != ui::LeaseStage::Shown || status.requested ||
        ui::native_panels::PanelInput().Blocked() || screen.Busy()) return;
    after_close = false;
    if (!game::clock::Offline() || !game::clock::NormalClockRoom() ||
        !screen.Begin({game::clock::RequestTimeMenu, game::clock::MenuIdle}, game::clock::Room())) Error(ScreenText);
}
void StepList() {
    if (list == ListKind::None) return;
    const auto pad = gate.Filter(ui::input::Read(), ui::native_panels::PanelInput().Blocked());
    const std::uint16_t keys = pad.buttons, pressed = static_cast<std::uint16_t>(keys & ~last_keys);
    last_keys = keys;
    const int selected = Catalog().TakeDecision();
    if (pressed & ui::input::button::B) { CloseList(); return; }
    if (searching) { if (!game::chat::Open()) CloseList(); return; }
    if (selected >= 0 && std::size_t(selected) < (list == ListKind::Commands ? std::size(CommandRows) : row_ids.size())) {
        if (list == ListKind::Names && (selected == prev_row || selected == next_row)) {
            if (selected == prev_row) --page; else ++page;
            FillPage();
            return;
        }
        if (list == ListKind::Commands) { CloseList(); Replace(CommandInsert[selected]); }
        else AddItem(row_ids[std::size_t(selected)]);
    } else if (!game::chat::Open()) CloseList();
}
void Run(const Command &command) {
    if (list != ListKind::None || retiring || after_close || screen.Busy() || item_waiting) { Error(BusyText); return; }
    const bool closet_view = closet.Get();
    switch (command.kind) {
    case Kind::List: OpenCommands(); break;
    case Kind::ItemId:
        if (closet_view) { Error(ClosetNotYetText); break; }
        item_id = command.item; item_wait = 0; item_waiting = true;
        game::items::SharedNames().Request();
        StepItemWait();
        break;
    case Kind::ItemName:
        if (closet_view) Error(ClosetNotYetText); else OpenNames(command.query);
        break;
    case Kind::Weather:
        if (game::cheats::WriteWeather(command.weather) != game::Result::Ok) Error("天気の処理が競合しています。");
        break;
    case Kind::Style: Error(NotYetText); break;
    case Kind::TimeMenu:
        // チャットを閉じ（取消の結果）、閉じ終わって地図が戻ってから時刻の窓を開く。
        if (!game::chat::Cancel()) { Error(ScreenText); break; }
        after_close = true; wait_frames = 0;
        break;
    case Kind::Time: ChangeTime(command); break;
    default: Error(FormatText); break;
    }
}
void Disable() {
    hotkey_pause = false; hotkey_blocked = 0; hotkey_held = false;
    if (list != ListKind::None) CloseList();
    after_close = false; item_waiting = false; incoming = false;
}

void Step() {
    missed = seen.Take() ? 0 : std::min(missed + 1, 2u);
    const bool now = missed < 2;
    if (enabled && !now) Disable();
    if (!enabled && now) game::items::SharedNames().Request(); // 名前は先に読み始めておく
    enabled = now;
    // 開け閉めの時の指は、離すまでゲームへ渡さない。
    if (touch_capture && !ui::input::Read().touching) touch_capture = false;
    block::Global().Set(input_owner, {touch_capture ? block::part::Touch : 0u, 0});
    // 時刻の窓は項目を OFF にしても、開いた窓の終わりと地図の戻りを見届ける。
    const auto event = screen.Step(ui::bottom_screen_lease::Status(), game::clock::Room(),
                                   enabled && game::clock::Offline() && game::clock::NormalClockRoom());
    if (event == ui::NativeScreen::Event::Failed) Error(ScreenText);
    if (retiring && !Catalog().InUse()) { retiring = false; list_pause = false; }
    if (busy_error) { busy_error = false; Error(BusyText); }
    if (bad_command) { bad_command = false; Error(FormatText); }
    if (!enabled) { incoming = false; return; }
    StepAfterClose();
    StepSearch();
    StepItemWait();
    StepList();
    if (!incoming) return;
    char text[100];
    std::memcpy(text, incoming_text, sizeof(text));
    incoming = false;
    Run(Parse(text));
}

void StepItem(bool, menu::u16 mask) { hotkey = mask; seen.Set(); }
void ViewApplied(menu::s32 value) { closet.Set(value == 1); }

bool Wire() {
    if (ready) return true;
    static bool registered = false;
    if (!registered) {
        game::chat::SetCommandClient(&client);
        if (!game::chat::AddKeyboardFilter(&filter)) return false;
        registered = true;
    }
    if (!game::clock::Wire()) return false;
    if (game::chat::Wire() != game::Result::Ok) { game::clock::Shutdown(); return false; }
    if (block::Global().Acquire("chat commands", input_owner) != block::Result::Ok) {
        game::PausedGame pause;
        game::chat::Shutdown(); game::clock::Shutdown();
        return false;
    }
    const auto change = core::frame::Global().Add(Step, 100);
    if (change.result != core::frame::Result::Queued && change.result != core::frame::Result::Unchanged) {
        game::PausedGame pause;
        game::chat::Shutdown(); game::clock::Shutdown();
        block::Global().Release(input_owner);
        return false;
    }
    ready = true;
    return true;
}
void Shutdown() {
    game::PausedGame pause;
    core::frame::Global().Remove(Step);
    if (list != ListKind::None) Catalog().Close();
    list = ListKind::None; retiring = searching = after_close = item_waiting = incoming = false;
    list_pause = hotkey_pause = enabled = false; hotkey_blocked = 0;
    game::chat::Shutdown(); game::clock::Shutdown();
    block::Global().Release(input_owner);
    ready = false;
}
const core::Feature feature{"chat_commands", Wire, Shutdown, core::ShutdownStage::GameHooks};
const menu::Bound bindings[] = {
    GOHAN_ITEM(menu::MenuId::GameKeyboardChatCommands, menu::Hold{.step_with = StepItem}),
    GOHAN_ITEM(menu::MenuId::GameKeyboardSearchView, menu::SettingValue{.applied = ViewApplied}),
};
} // namespace
const core::Feature &Feature() { return feature; }
std::span<const menu::Bound> Bindings() { return bindings; }
} // namespace gohan::features::chat
