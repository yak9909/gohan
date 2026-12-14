#include "game/pocket_screen.hpp"
#include "game/memory.hpp"

namespace gohan::game {
namespace {
using namespace generated;
constexpr unsigned ClosingFlag = 0x24; // 閉じ始めた画面で立つ 1 B
generated::BsMenuItem *Pocket(std::uintptr_t address) {
    if (!memory::IsHeapPointer(address) || !memory::Readable(address, ClosingFlag + 1)) return nullptr;
    if (*reinterpret_cast<const std::uint32_t *>(address) != BsMenuItem_vtable ||
        *reinterpret_cast<const std::uint8_t *>(address + ClosingFlag)) return nullptr;
    return reinterpret_cast<generated::BsMenuItem *>(address);
}
} // namespace
generated::BsMenuItem *ActivePocketScreen() {
    if (auto *active = Pocket(reinterpret_cast<std::uintptr_t>(*reinterpret_cast<void **>(g_ActiveBsMenuItem_addr))))
        return active;
    auto *node = *reinterpret_cast<AcnlMenuScreenNodeF006 **>(g_MenuScreenListHead_addr);
    for (unsigned i = 0; i < 64; ++i) {
        const auto address = reinterpret_cast<std::uintptr_t>(node);
        if (!memory::IsHeapPointer(address) || !memory::Readable(address, sizeof(*node))) break;
        if (auto *pocket = Pocket(reinterpret_cast<std::uintptr_t>(node->actor))) return pocket;
        if (node->next == node) break;
        node = node->next;
    }
    return nullptr;
}
} // namespace gohan::game
