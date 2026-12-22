#include "game/keyboard_keys.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"

namespace gohan::game::keyboard_keys {
namespace {
using namespace generated;
// 部品の一覧の番兵。節の 4 バイト前が部品。
constexpr std::uintptr_t List = 0x00AD0630;
// 0 でなければ、ゲームは部品を更新しない。
constexpr std::uintptr_t Stopped = 0x0095819C;
constexpr std::uint32_t StopFlags = 0x107;
constexpr std::uintptr_t InputButton = 0x008FD060, RepeatButton = 0x008FD2F0;
std::uint32_t Word(std::uintptr_t address) { return *reinterpret_cast<const std::uint32_t *>(address); }
} // namespace

bool Supported() {
    // 状態ごとの処理が、後片付けの順を確かめた物と同じ。
    const CodeCheck checks[] = {
        {KeyboardAnimsDone_addr, KeyboardAnimsDone_len, KeyboardAnimsDone_crc32},
        {InputButton + 0x28, 4, WordCrc32(0x004F6264)},  {InputButton + 0x2C, 4, WordCrc32(0x004F62F0)},
        {InputButton + 0x30, 4, WordCrc32(0x004F6A8C)},  {RepeatButton + 0x28, 4, WordCrc32(0x004FCB50)},
        {RepeatButton + 0x2C, 4, WordCrc32(0x004FCBEC)},
    };
    return VerifyNative(checks);
}
void SkipReleaseWait(std::uint32_t flags) {
    if ((flags & StopFlags) || Word(Stopped)) return;
    const auto done = [](std::uint8_t *key) {
        return reinterpret_cast<int (*)(void *, int)>(KeyboardAnimsDone_addr)(key, 2) != 0;
    };
    std::uintptr_t node = Word(List);
    for (unsigned i = 0; i < 1024 && node != List && memory::IsHeapPointer(node); ++i, node = Word(node)) {
        auto *key = reinterpret_cast<std::uint8_t *>(node - 4);
        const auto type = Word(node - 4);
        if (type == InputButton || type == RepeatButton) Finish(key, type == RepeatButton, done);
    }
}
} // namespace gohan::game::keyboard_keys
