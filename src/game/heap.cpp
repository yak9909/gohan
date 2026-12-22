#include "game/heap.hpp"
#include "game/generated/api.hpp"
namespace gohan::game::heap {
namespace {
using namespace generated;
constexpr unsigned HeapDirection = 0x50; // 1 = 頭から取る、-1 = 末尾から取る
SeadExpHeapPrefix *Find(Kind kind) {
    SeadExpHeapPrefix *heap = nullptr;
    if (kind == Kind::Command) {
        auto *mgr = *reinterpret_cast<g_GraphicMemoryMgr_t *>(g_GraphicMemoryMgr_addr);
        if (mgr) heap = static_cast<SeadExpHeapPrefix *>(mgr->commandHeap);
    } else {
        auto *alloc = *reinterpret_cast<SsysMaAllocator **>(
            kind == Kind::Layout ? g_UiLayoutAllocator_addr : g_UiResourceAllocator_addr);
        if (alloc) heap = alloc->heap;
    }
    return heap && heap->vptr == reinterpret_cast<const vtbl_sead_ExpHeap_t *>(vtbl_sead_ExpHeap_addr) ? heap : nullptr;
}
} // namespace
Room Measure(Kind kind, int alignment) {
    auto *heap = Find(kind);
    Room room;
    if (!heap) return room;
    room.free_bytes = reinterpret_cast<sead_ExpHeap_getFreeSize_t>(sead_ExpHeap_getFreeSize_addr)(heap);
    room.contiguous_bytes = reinterpret_cast<sead_ExpHeap_getMaxAllocatableSize_t>(sead_ExpHeap_getMaxAllocatableSize_addr)(heap, alignment);
    room.measured = true;
    return room;
}
bool LayoutRoom() { return Measure(Kind::Layout).Allows(0x10000, 0x2000); }
bool LayoutReserveLeft() { return Measure(Kind::Layout).Allows(192 * 1024, 0); }
bool TailBlock::Allocate(Kind kind, std::uint32_t bytes, std::uint32_t alignment) {
    auto *heap = Find(kind);
    if (memory_ || !heap || !bytes || alignment < 4 || alignment > 0x10000 || (alignment & (alignment - 1))) return false;
    const auto direction = reinterpret_cast<const std::int8_t *>(heap)[HeapDirection];
    if (direction != 1 && direction != -1) return false;
    // 整列の符号を向きと逆にすると、ヒープの末尾の側から取る。
    memory_ = heap->vptr->try_alloc(heap, bytes, direction == 1 ? -int(alignment) : int(alignment));
    owner_ = memory_ ? heap : nullptr;
    return memory_ != nullptr;
}
void TailBlock::Reset() {
    if (memory_) {
        auto *heap = static_cast<SeadExpHeapPrefix *>(owner_);
        heap->vptr->free(heap, memory_);
    }
    owner_ = memory_ = nullptr;
}
} // namespace gohan::game::heap
