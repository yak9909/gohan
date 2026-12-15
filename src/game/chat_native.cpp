#include "game/chat.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "core/utf.hpp"
#include <CTRPluginFramework.hpp>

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
// 入力の制限のうち、コマンドの間だけ外す旗（数字の制限）。
constexpr std::uint32_t NumberLimits = 0x30;

const CommandClient *client = nullptr;
const KeyboardFilter *filters[2] = {};
bool wired = false;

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
bool Paused() {
    for (const auto *f : filters) if (f && f->paused && f->paused()) return true;
    return false;
}
__attribute__((noinline)) int Wait(void *self) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    bool block = false;
    // 見張りは毎フレーム全部呼ぶ（押した瞬間の判定を見逃さない）。
    for (const auto *f : filters) if (f && f->wait && f->wait()) block = true;
    if (!block) return hook.OriginalFunction<int>(self);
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
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (Paused()) return 0;
    return hook.OriginalFunction<int>(tm, ch, romaji, combine);
}
__attribute__((noinline)) int Backspace(TextManager *tm, int silent) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (Paused()) return 0;
    return hook.OriginalFunction<int>(tm, silent);
}

const HookSpec hooks[] = {
    {{ChatSend_addr, ChatSend_len, ChatSend_crc32}, reinterpret_cast<std::uintptr_t>(Send), HookKind::Redirect},
    {{ChatReturnWait_addr, ChatReturnWait_len, ChatReturnWait_crc32}, reinterpret_cast<std::uintptr_t>(ReturnWait), HookKind::Mitm},
    {{KeyboardWait_addr, KeyboardWait_len, KeyboardWait_crc32}, reinterpret_cast<std::uintptr_t>(Wait), HookKind::Mitm},
    {{KeyboardInputChar_addr, KeyboardInputChar_len, KeyboardInputChar_crc32}, reinterpret_cast<std::uintptr_t>(InputChar), HookKind::Mitm},
    {{KeyboardBackspace_addr, KeyboardBackspace_len, KeyboardBackspace_crc32}, reinterpret_cast<std::uintptr_t>(Backspace), HookKind::Mitm},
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
    };
    if (!VerifyNative(checks)) return Result::Unsupported;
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
#undef CALL
} // namespace gohan::game::chat
