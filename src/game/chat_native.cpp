#include "game/chat.hpp"
#include "game/chat_edit.hpp"
#include "game/generated/api.hpp"
#include "game/game_sound.hpp"
#include "game/hook_batch.hpp"
#include "game/keyboard_keys.hpp"
#include "game/keyboard_pictures.hpp"
#include "game/lyt/arc_layout.hpp"
#include "game/memory.hpp"
#include "core/utf.hpp"
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cstring>

namespace gohan::game::chat {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
template <class T> T &At(void *object, unsigned offset) {
    return *reinterpret_cast<T *>(static_cast<std::uint8_t *>(object) + offset);
}
// 型の無い大域: 入力欄の TextManager の場所と、送信の結果を出す関数の先頭の LDR が読む値。
constexpr std::uintptr_t ChatTextManager = 0x00958114;
constexpr std::uintptr_t KeyboardGuiStateBase = 0x009580E0;
// 2 ならカタカナの入力。
constexpr std::uintptr_t KeyboardKanaMode = 0x00AD0548;
// メニューの管理の +492 がチャットの窓。窓の +0x50 が入力欄の器（窓の +0x58 の 65 字）、+0xDC がキーボード。
constexpr unsigned MgrChat = 492, ChatBuffer = 0x50, ChatCapacity = 0x54, ChatStorage = 0x58, ChatKeyboard = 0xDC;
constexpr unsigned ChatLimit = 32;
// キーボードの送信・取消などのボタン（+920 が押下の制御）。
constexpr unsigned KeyboardButtons[] = {1416, 1420, 1424};
constexpr unsigned ButtonControl = 920;
// キーボードの +4424 が立っていれば、ボタンの結果をメニューの入力の結果にも書く（タブがチャットの終わりに読む）。
// +4580 は押したボタンの結果（送信 2・取消 1）。
// +176 は今の段の毎フレームの関数。
constexpr unsigned KeyboardTabNotice = 4424, KeyboardResult = 4580, KeyboardCalc = 176;
// 開くアニメと、続くボタンの登場の段の毎フレームの関数。
constexpr std::uintptr_t KeyboardOpening = 0x0057CB20, KeyboardButtonsIn = 0x0057CA00;
// +1372 は背景の配置（開閉のアニメはこの中の N_All を動かす）、+4416 は今のキー配列（配列の +0x110 がその配置）。
// 配置の +72 が根の Pane。
constexpr unsigned KeyboardBackground = 1372, KeyboardKeyset = 4416, KeysetLayout = 0x110, LayoutRoot = 72;
// キー配列の背面。どの配列も 320×142、中心は y -27。上端だけを 18 画素上げ、候補欄の行の地にする。
constexpr float PanelHeight = 142.0f, PanelCenter = -27.0f, PanelGrow = 18.0f;
// 入力の制限のうち、コマンドの間だけ外す旗（数字の制限）。
constexpr std::uint32_t NumberLimits = 0x30;

const CommandClient *client = nullptr;
const KeyboardFilter *filters[2] = {};
bool wired = false;

// 漢字変換。
bool ValidAddress(const void *address) { return memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(address)); }
// 型の無い関数。字の挿入の最後の引数（声の高さ）はスタックで渡す小数なので、0 を整数で渡す。
void RemoveText(TextManager *tm, int position, int count) {
    reinterpret_cast<int (*)(TextManager *, int, int)>(ChatDeleteRange_addr)(tm, position, count);
}
int InsertText(TextManager *tm, char16_t ch, int position) {
    return reinterpret_cast<int (*)(TextManager *, int, int, int, std::uint32_t)>(ChatInsertChar_addr)(tm, ch, position, 0, 0);
}
void FinishKey(TextManager *tm) { reinterpret_cast<int (*)(TextManager *, int)>(ChatFinishKey_addr)(tm, 1); }
// keep_anchor が真なら、選択の起点を残して動かす（起点からの範囲を選ぶ）。
void SetCursor(TextManager *tm, int position, bool keep_anchor = false) {
    reinterpret_cast<int (*)(TextManager *, int, int, int)>(ChatSetCursor_addr)(tm, position, 1, keep_anchor ? 0 : 1);
}
Conversion conversion({ValidAddress, RemoveText, InsertText, FinishKey});
bool editing = false, composing = false, panel_extended = false;
bool (*edit_keys)() = nullptr;
edit::Request request = edit::Request::None;
Conversion::Start begin_result = Conversion::Start::NoTarget;
char16_t apply_text[CandidateLimit];
std::size_t apply_length = 0;

TextManager *Manager() {
    auto *tm = *reinterpret_cast<TextManager **>(ChatTextManager);
    return memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(tm)) ? tm : nullptr;
}

// 元の送信の結果を出す関数。先頭の PC 相対の LDR と同じ値を r2 に入れて、先頭の次の命令へ入る。
__attribute__((naked, noinline)) void PublishOriginal(std::uint32_t, std::int32_t) {
    // 出力の無い asm は消されない。
    asm("ldr r2, =%c0\n\t"
                 "ldr pc, =%c1\n\t"
                 ".ltorg"
                 :: "i"(KeyboardGuiStateBase), "i"(TextInput_PublishResult_addr + 4));
}

__attribute__((noinline)) void Send(std::uint32_t ready, std::int32_t result) {
    if (client && ready == 1 && result == AcnlKeyboard_Submit && client->active()) {
        char text[100];
        if (ReadText(text, sizeof(text))) {
            const auto take = client->send(text);
            if (take == Take::Taken) SetText(nullptr);
            // 結果を出さず、キーボードの待ちへ戻す（チャットは閉じない）。
            if (take != Take::NotCommand) return;
        }
    }
    PublishOriginal(ready, result);
}
__attribute__((noinline)) int ReturnWait(void *self) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    char text[100];
    const bool command = client && client->active() && ReadText(text, sizeof(text)) && client->is_command(text);
    if (!command) return hook.OriginalFunction<int>(self);
    // 島のチャットの数字の制限でコマンドが打てない。コマンドの間だけ外して戻す。
    // 書いた値は元の関数の呼び出しの前に必ずメモリへ出る（呼び出し先が読む大域）。
    auto &flags = *reinterpret_cast<std::uint32_t *>(vc_NUMBERS_addr);
    const std::uint32_t saved = flags;
    flags = saved & ~NumberLimits;
    const int value = hook.OriginalFunction<int>(self);
    flags = saved;
    return value;
}
// 1 フレームに 1 つ、頼まれた書き換えを行う。
void StepEdit() {
    using edit::Request;
    auto *tm = Manager();
    const auto taken = request;
    if (taken == Request::Begin) begin_result = conversion.Begin(tm);
    else if (taken == Request::Apply) conversion.Apply(tm, {apply_text, apply_length});
    // キーボードの Enter と同じ処理。未確定の字があれば確定し、送信はしない。
    else if (taken == Request::Enter && conversion.Sane(tm)) CALL(TextManager_InputChar)(tm, u'\n', 0, 0);
    else if (taken >= Request::SelectAll && conversion.Sane(tm)) {
        if (taken == Request::SelectAll) {
            SetCursor(tm, 0);
            if (tm->length > 0) SetCursor(tm, tm->length, true);
        } else if (taken == Request::Deselect) SetCursor(tm, tm->cursor);
        else SetCursor(tm, Conversion::StepPosition(tm, taken == Request::Left ? -1 : 1));
        sound::Play(taken == Request::Left || taken == Request::Right ? sound::KeyMove : sound::KeySelectAll);
    }
    request = Request::None;
    conversion.Refresh(tm);
}
NwLytPane *FindPane(std::uint8_t *layout, const char *name) {
    if (!ValidAddress(layout) || !ValidAddress(At<void *>(layout, LayoutRoot))) return nullptr;
    auto *pane = reinterpret_cast<NwLytPane *(*)(void *, const char *)>(ChatFindPane_addr)(layout, name);
    return ValidAddress(pane) ? pane : nullptr;
}
std::uint8_t *Keyboard() {
    auto *keyboard = static_cast<std::uint8_t *>(*reinterpret_cast<g_BsSkb_t *>(g_BsSkb_addr));
    return ValidAddress(keyboard) ? keyboard : nullptr;
}
// 配列を切り替えると Pane は作り直され、同じ番地に別の物が来ることもある。番地を覚えず、毎回今の大きさで見分ける。
void AdjustPanel(bool wanted) {
    panel_extended = false;
    auto *keyboard = Keyboard();
    auto *keyset = keyboard ? At<std::uint8_t *>(keyboard, KeyboardKeyset) : nullptr;
    auto *pane = ValidAddress(keyset) ? FindPane(At<std::uint8_t *>(keyset, KeysetLayout), "W_ktpShade") : nullptr;
    if (!pane) return;
    constexpr float tall = PanelHeight + PanelGrow, raised = PanelCenter + PanelGrow / 2;
    const bool original = pane->height == PanelHeight && pane->translate[1] == PanelCenter;
    const bool extended = pane->height == tall && pane->translate[1] == raised;
    if (!original && !extended) return;
    if (wanted != extended) {
        lyt::SetSize(pane, pane->width, wanted ? tall : PanelHeight);
        lyt::SetPosition(pane, pane->translate[0], wanted ? raised : PanelCenter);
    }
    panel_extended = wanted;
}
bool Paused() {
    for (const auto *f : filters) if (f && f->paused && f->paused()) return true;
    return false;
}
__attribute__((noinline)) int Wait(void *self) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    bool block = false;
    // 見張りは毎フレーム全部呼ぶ（押した瞬間の判定を見逃さない）。
    for (const auto *f : filters) if (f && f->wait && f->wait()) block = true;
    if (!block) {
        if (editing) {
            StepEdit();
            block = edit_keys && edit_keys();
        }
        if (!block) return hook.OriginalFunction<int>(self);
    }
    // ホットキーや重ねた一覧の操作を、背後の送信・取消へ渡さない。
    for (const unsigned offset : KeyboardButtons) {
        auto *button = At<std::uint8_t *>(self, offset);
        if (!button) continue;
        void *control = button + ButtonControl;
        CALL(ButtonActionControl_ResetAllButtons)(control);
        At<void (*)(void *)>(At<void *>(control, 0), 12)(control);
    }
    return 0;
}
__attribute__((noinline)) int InputChar(TextManager *tm, std::uint16_t ch, int romaji, int combine) {
    // かなの配列はローマ字の旗を立てずに呼ぶので、どのキーから来たかは戻り番地で見分ける。
    const auto caller = reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (Paused()) return 0;
    if (!editing) return hook.OriginalFunction<int>(tm, ch, romaji, combine);
    const auto before = conversion.Before(tm, static_cast<char16_t>(ch), {
        .kana = caller == ChatKanaKey_addr + 4 || caller == ChatKanaKeyAlt_addr + 4 || caller == ChatKanaMark_addr + 4,
        .romaji = romaji != 0,
        .compose = composing && Open(),
        .katakana = *reinterpret_cast<const std::uint32_t *>(KeyboardKanaMode) == 2,
    });
    const int result = hook.OriginalFunction<int>(tm, ch, romaji, combine);
    conversion.After(tm, before, result != 0);
    return result;
}
__attribute__((noinline)) int Backspace(TextManager *tm, int silent) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (Paused()) return 0;
    if (editing && conversion.Backspace(tm)) return 1;
    const bool composed = editing && conversion.Composed(tm);
    const int result = hook.OriginalFunction<int>(tm, silent);
    if (composed) conversion.Track(tm, true);
    return result;
}
// キーボードの毎フレームの処理は「今の段（開閉・入力待ち・配列の切り替え）→ キーの更新」の順。
// ここで背面を直せば、どの段でも、配列を作り直した同じフレームの描く前に済む。
__attribute__((noinline)) int UpdateButtons(std::uint32_t flags) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (editing) keyboard_keys::SkipReleaseWait(flags);
    const int result = hook.OriginalFunction<int>(flags);
    const bool active = editing && Open();
    AdjustPanel(active);
    if (active) {
        auto *keyboard = Keyboard();
        const auto *keyset = keyboard ? At<void *>(keyboard, KeyboardKeyset) : nullptr;
        // 配列の種類は、作り直しより先に変わる。配列が揃っている段（開くアニメ・入力待ち）でだけ取る。
        const auto calc = keyboard ? At<std::uintptr_t>(keyboard, KeyboardCalc) : 0;
        const bool settled = calc == BsSkb_Wait_Calc_addr || calc == KeyboardOpening || calc == KeyboardButtonsIn;
        keyboard_pictures::Step(keyboard, settled && ValidAddress(keyset) ? keyset : nullptr);
    } else keyboard_pictures::Step(nullptr, nullptr);
    return result;
}

const HookSpec hooks[] = {
    {{ChatSend_addr, ChatSend_len, ChatSend_crc32}, reinterpret_cast<std::uintptr_t>(Send), HookKind::Redirect},
    {{ChatReturnWait_addr, ChatReturnWait_len, ChatReturnWait_crc32}, reinterpret_cast<std::uintptr_t>(ReturnWait), HookKind::Mitm},
    {{KeyboardWait_addr, KeyboardWait_len, KeyboardWait_crc32}, reinterpret_cast<std::uintptr_t>(Wait), HookKind::Mitm},
    {{KeyboardInputChar_addr, KeyboardInputChar_len, KeyboardInputChar_crc32}, reinterpret_cast<std::uintptr_t>(InputChar), HookKind::Mitm},
    {{KeyboardBackspace_addr, KeyboardBackspace_len, KeyboardBackspace_crc32}, reinterpret_cast<std::uintptr_t>(Backspace), HookKind::Mitm},
    {{KeyboardUpdateButtons_addr, KeyboardUpdateButtons_len, KeyboardUpdateButtons_crc32}, reinterpret_cast<std::uintptr_t>(UpdateButtons), HookKind::Mitm},
};
HookBatch batch(NativeHookBackend(), hooks);
} // namespace

void SetCommandClient(const CommandClient *c) { if (!wired) client = c; }
bool AddKeyboardFilter(const KeyboardFilter *filter) {
    if (wired || !filter) return false;
    for (auto &slot : filters) if (!slot) { slot = filter; return true; }
    return false;
}
Result Wire() {
    if (wired) return Result::Ok;
    // 送信の結果を出す関数の先頭の LDR が読む定数（関数の直後）も、入口で補う値と同じか確かめる。
    const CodeCheck checks[] = {
        {ChatSend_addr + ChatSend_len, 4, WordCrc32(KeyboardGuiStateBase)},
        {ChatSetText_addr, 4, ChatSetText_crc32},
        {ChatResetButtons_addr, 4, ChatResetButtons_crc32},
        {ChatDeleteRange_addr, ChatDeleteRange_len, ChatDeleteRange_crc32},
        {ChatInsertChar_addr, ChatInsertChar_len, ChatInsertChar_crc32},
        {ChatFinishKey_addr, ChatFinishKey_len, ChatFinishKey_crc32},
        {ChatKanaKey_addr, ChatKanaKey_len, ChatKanaKey_crc32},
        {ChatKanaKeyAlt_addr, ChatKanaKeyAlt_len, ChatKanaKeyAlt_crc32},
        {ChatKanaMark_addr, ChatKanaMark_len, ChatKanaMark_crc32},
        {ChatSetCursor_addr, ChatSetCursor_len, ChatSetCursor_crc32},
        {ChatFindPane_addr, ChatFindPane_len, ChatFindPane_crc32},
    };
    if (!VerifyNative(checks) || !keyboard_keys::Supported() || !keyboard_pictures::Supported()) return Result::Unsupported;
    const auto result = batch.Wire();
    wired = result == Result::Ok;
    return result;
}
void Shutdown() {
    batch.Shutdown();
    wired = false;
}

bool Open() {
    // 作り直しの途中などで欄に半端な値が残ることがある。ヒープの中の番地だけ読む。
    auto *mgr = *reinterpret_cast<g_BsMenuMgr_t *>(g_BsMenuMgr_addr);
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(mgr))) return false;
    auto *chat = At<std::uint8_t *>(mgr, MgrChat);
    if (!memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(chat)) || At<std::uintptr_t>(chat, 0) != BsMenuChat_vtable)
        return false;
    const auto storage = reinterpret_cast<std::uintptr_t>(chat + ChatStorage);
    if (At<std::uintptr_t>(chat, ChatBuffer) != storage || At<std::uint32_t>(chat, ChatCapacity) != 65 ||
        !At<void *>(chat, ChatKeyboard) || !*reinterpret_cast<g_BsSkb_t *>(g_BsSkb_addr)) return false;
    auto *tm = Manager();
    return tm && reinterpret_cast<std::uintptr_t>(tm->buffer) == storage;
}
bool ReadText(char *out, std::size_t capacity) {
    if (!out || !capacity) return false;
    out[0] = 0;
    if (!Open()) return false;
    auto *tm = Manager();
    const auto length = tm->length, limit = tm->max_length;
    if (length <= 0 || length > int(ChatLimit) || limit > int(ChatLimit) || length > limit ||
        !memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(tm->buffer))) return false;
    const auto converted = core::ToUtf8({reinterpret_cast<const char16_t *>(tm->buffer), std::size_t(length)}, out, capacity);
    return converted.valid && !converted.truncated;
}
void SetText(const char16_t *text) {
    auto *tm = Manager();
    if (!tm) return;
    CALL(TextManager_SetText)(tm, reinterpret_cast<const std::uint16_t *>(text), -1);
    // 置き換えのカーソルは先頭。コマンドの続きを打てるよう末尾へ。
    if (text) tm->cursor = tm->length;
}
bool Cancel() {
    if (!Open()) return false;
    // キーボードの取消のボタンと同じ順で知らせる。結果 1 を出すだけでは、メニューの入力の結果が送信の 1
    // （起動時は 2）のまま残り、チャットの終わりを待つタブが「チャットから戻る」へ進まず、タブの決定を待ち続ける。
    // 取消のボタンが効くのは入力待ちの間だけ。閉じ始めた後に重ねて知らせない。
    auto *keyboard = static_cast<std::uint8_t *>(*reinterpret_cast<g_BsSkb_t *>(g_BsSkb_addr));
    if (!keyboard || At<std::uintptr_t>(keyboard, KeyboardCalc) != BsSkb_Wait_Calc_addr) return false;
    if (At<std::uint8_t>(keyboard, KeyboardTabNotice)) *reinterpret_cast<g_MenuInputResult_t *>(g_MenuInputResult_addr) = 0;
    At<std::int32_t>(keyboard, KeyboardResult) = AcnlKeyboard_Cancel;
    PublishOriginal(1, AcnlKeyboard_Cancel);
    return true;
}
bool Retired() {
    auto *mgr = *reinterpret_cast<g_BsMenuMgr_t *>(g_BsMenuMgr_addr);
    // 入力欄の結び付きは閉じる途中で外れる。チャットの窓とキーボードが消えるまで待つ。
    return memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(mgr)) && !At<void *>(mgr, MgrChat) && !*reinterpret_cast<g_BsSkb_t *>(g_BsSkb_addr);
}

namespace edit {
void Enable(bool on, bool (*keys)()) {
    if (editing && !on) {
        Cancel();
        conversion.Release(Manager());
    }
    editing = on;
    edit_keys = on ? keys : nullptr;
}
void Compose(bool on) { composing = on; }
bool Ready() { return wired; }
bool Paused() { return chat::Paused(); }
bool Pending() { return request != Request::None; }
bool Post(Request next) {
    if (Pending() || !editing) return false;
    request = next;
    return true;
}
bool PostApply(std::span<const char16_t> text) {
    if (text.empty() || text.size() > CandidateLimit || !Post(Request::Apply)) return false;
    std::copy(text.begin(), text.end(), apply_text);
    apply_length = text.size();
    return true;
}
void Cancel() {
    request = Request::None;
    conversion.End(Manager());
}
bool AllSelected() { return conversion.AllSelected(Manager()); }
bool KeyPictures() { return keyboard_pictures::Ready(); }
std::uint32_t TargetKey() { return conversion.TargetKey(Manager()); }
Conversion::State Current() { return conversion.Current(); }
bool Applied() { return conversion.Applied(); }
Conversion::Start BeginResult() { return begin_result; }
std::span<const char16_t> Reading() { return conversion.Reading(); }
bool TakeReverted() { return conversion.TakeReverted(); }
int Shift() {
    auto *keyboard = Keyboard();
    const auto *pane = keyboard ? FindPane(At<std::uint8_t *>(keyboard, KeyboardBackground), "N_All") : nullptr;
    if (!pane || !(pane->translate[1] > -1000.0f && pane->translate[1] < 1000.0f)) return 0;
    const float down = -pane->translate[1];
    return static_cast<int>(down + (down < 0 ? -0.5f : 0.5f));
}
bool PanelExtended() { return panel_extended; }
} // namespace edit
#undef CALL
} // namespace gohan::game::chat
