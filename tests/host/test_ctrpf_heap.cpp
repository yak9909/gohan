// CTRPF 専用予約を必要な間だけ取る処理を、実際の Heap と MemPool を使用して試す。
// newlib、ロックとアドレス木のみ代役。実機と異なるポインタ配置を強制する。
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
// mem_pool.h が使う C 互換ヘッダーも、計測用マクロを定義する前に読み込む。
#include <stdlib.h>
#include <cstring>
#include <cstdio>
#include <thread>
#include <vector>
#include <mutex>

namespace {
struct Allocation { void *raw, *ptr; std::size_t bytes; };
std::vector<Allocation> allocated;
std::size_t failSize = 0;
void *TrackedMalloc(std::size_t size) {
    if (size == failSize) { failSize = 0; return nullptr; }
    auto *raw = std::malloc(size + 127);
    if (!raw) return nullptr;
    auto *ptr = reinterpret_cast<void *>((reinterpret_cast<std::uintptr_t>(raw) + 127) & ~std::uintptr_t(127));
    allocated.push_back({raw, ptr, size});
    return ptr;
}
void TrackedFree(void *ptr) {
    if (!ptr) return;
    const auto it = std::find_if(allocated.begin(), allocated.end(), [=](const Allocation &a) { return a.ptr == ptr; });
    assert(it != allocated.end());
    std::free(it->raw);
    allocated.erase(it);
}
}
#define malloc TrackedMalloc
#define free TrackedFree
#include "../../third_party/libctrpf/source/ctrulibExtension/allocator/mem_pool.cpp"
#include "../../third_party/libctrpf/source/CTRPluginFrameworkImpl/System/Heap.cpp"
#undef free
#undef malloc

namespace {
using namespace CTRPluginFramework::Heap;
constexpr std::size_t Capacity = 768 * 1024, SearchPool = 384 * 1024, SearchStorage = 320 * 1024;
void Idle() { assert(!__ctrpf_heap && allocated.empty()); }
void Cycle() {
    Idle();
    assert(SpaceFree() == Capacity); Idle();
    auto *pool = static_cast<std::uint8_t *>(Alloc(SearchPool));
    auto *results = static_cast<std::uint8_t *>(Alloc(SearchStorage));
    assert(pool && results && !(reinterpret_cast<std::uintptr_t>(pool) & 127));
    std::memset(pool, 0xA5, SearchPool); std::memset(results, 0x5A, SearchStorage);
    assert(SpaceFree() == Capacity - SearchPool - SearchStorage);
    assert(!Alloc(Capacity) && !Realloc(pool, Capacity));
    Free(results); assert(__ctrpf_heap && std::all_of(pool, pool + SearchPool, [](auto b) { return b == 0xA5; }));
    Free(pool); Idle();
    auto *full = MemAlign(Capacity, 16); assert(full && SpaceFree() == 0 && !Alloc(1));
    Free(full); Idle();
    auto *first = static_cast<std::uint8_t *>(MemAlign(64, 64)); assert(first && !(reinterpret_cast<std::uintptr_t>(first) & 63));
    std::memset(first, 0x1B, 64);
    auto *grown = static_cast<std::uint8_t *>(Realloc(first, 8192)); assert(grown);
    assert(std::all_of(grown, grown + 64, [](auto b) { return b == 0x1B; }));
    assert(Realloc(grown, 16) == grown); Free(grown); Idle();
    Free(nullptr); assert(!Realloc(nullptr, 1)); Idle();
}
void Failures() {
    failSize = Capacity; assert(!Alloc(64)); Idle();
    failSize = sizeof(MemBlock); assert(!Alloc(64)); Idle();
    failSize = sizeof(addrMapNode); assert(!Alloc(64)); Idle();
    failSize = Capacity; assert(SpaceFree() == 0); Idle();
    failSize = sizeof(MemBlock); assert(SpaceFree() == 0); Idle();
    auto *old = static_cast<std::uint8_t *>(Alloc(64)); assert(old);
    std::memset(old, 0xA9, 64);
    failSize = sizeof(addrMapNode); assert(!Realloc(old, 16384));
    assert(std::all_of(old, old + 64, [](auto b) { return b == 0xA9; }));
    Free(old); Idle();
}
void Concurrent() {
    const auto loop = [] {
        for (unsigned i = 0; i < 100; ++i) {
            auto *p = static_cast<std::uint8_t *>(Alloc(16 * 1024)); assert(p);
            std::memset(p, i, 16 * 1024);
            std::this_thread::yield();
            assert(std::all_of(p, p + 16 * 1024, [=](auto b) { return b == i; }));
            assert(SpaceFree() < Capacity); Free(p);
        }
    };
    std::thread one(loop), two(loop); one.join(); two.join(); Idle();
}
}
int main() {
    __ctrpf_heap_size = Capacity;
    for (int i = 0; i < 3; ++i) Cycle();
    Failures(); Concurrent();
    std::puts("CTRPF heap: 3 search cycles, full, realloc, 6 failures, 200 concurrent acquisitions: OK");
}
