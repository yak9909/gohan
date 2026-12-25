#include "game/field_lists.hpp"
#ifdef GOHAN_DEV
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace gohan::game::field_lists {
namespace {
using Address = std::uintptr_t;
constexpr Address Groups = 0x009C3EE0; // 0 = 建物など、1 = 地面
constexpr unsigned GroupStride = 64;
// 一覧の並び: 先頭・書く所・数の上限。1 つ目と 2 つ目は {モデル, メッシュ}、3 つ目はモデルだけ。
constexpr unsigned Lists[3] = {8, 20, 32}, Words[3] = {2, 2, 1};
constexpr std::uint32_t OriginalRoom = 64;
constexpr unsigned Most[2] = {256, 768}, MostModels = 128;
constexpr CodeCheck Checks[] = {{0x004ED0A0, 288, 0xA04B9015}, {0x004ED458, 128, 0x493C8B79}, {0x004EDF60, 96, 0xEE977FB3}};
struct List { std::uint32_t begin, next, room; };
std::uint32_t building_pairs[2][Most[0] * 2], land_pairs[2][Most[1] * 2], models[2][MostModels];
std::uint32_t original[2][3]{};
bool ready = false, moved = false;

List &At(unsigned group, unsigned list) { return *reinterpret_cast<List *>(Groups + group * GroupStride + Lists[list]); }
std::uint32_t *Own(unsigned group, unsigned list, std::uint32_t &room) {
    if (list == 2) { room = MostModels; return models[group]; }
    room = Most[group];
    return group ? land_pairs[list] : building_pairs[list];
}
// 今フレームに積んだ分ごと移す。
void Move(List &list, std::uint32_t *to, std::uint32_t room, unsigned words) {
    const std::uint32_t bytes = std::min(list.next - list.begin, room * words * 4);
    std::memcpy(to, reinterpret_cast<const void *>(Address(list.begin)), bytes);
    list.begin = std::uint32_t(reinterpret_cast<Address>(to));
    list.next = list.begin + bytes;
    list.room = room;
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
void Enlarge() {
    if (!ready || moved) return;
    for (unsigned g = 0; g < 2; ++g) for (unsigned i = 0; i < 3; ++i) {
        const List &list = At(g, i);
        if (list.room != OriginalRoom || !memory::IsHeapPointer(list.begin) || list.next < list.begin) return; // まだ作られていない
    }
    for (unsigned g = 0; g < 2; ++g) for (unsigned i = 0; i < 3; ++i) {
        List &list = At(g, i);
        original[g][i] = list.begin;
        std::uint32_t room;
        auto *own = Own(g, i, room);
        Move(list, own, room, Words[i]);
    }
    moved = true;
}
void Restore() {
    if (moved) for (unsigned g = 0; g < 2; ++g) for (unsigned i = 0; i < 3; ++i)
        Move(At(g, i), reinterpret_cast<std::uint32_t *>(Address(original[g][i])), OriginalRoom, Words[i]);
    moved = ready = false;
}
} // namespace gohan::game::field_lists
#endif
