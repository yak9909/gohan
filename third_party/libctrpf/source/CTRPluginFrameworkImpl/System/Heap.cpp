#include "CTRPluginFramework/System/Mutex.hpp"
#include "CTRPluginFramework/System/Lock.hpp"

extern "C"
{
    #include "types.h"
    #include "3ds/util/rbtree.h"
}

#include "../../ctrulibExtension/allocator/mem_pool.h"
#include "../../ctrulibExtension/allocator/addrmap.h"
#include "CTRPluginFrameworkImpl/System/Heap.hpp"

#include <cstring>

namespace CTRPluginFramework
{
    namespace Heap
    {
        u8*     __ctrpf_heap = nullptr;
        u32     __ctrpf_heap_size = 0;

        static Mutex    _mutex;
        static MemPool  g_heapPool;
        static size_t   liveAllocations = 0;

        // Called under _mutex. A full pool has no free blocks, but remains initialized.
        // Release only when not a single client pointer can still be in use.
        static void ReleaseIdleHeap(void)
        {
            if (liveAllocations || !__ctrpf_heap) return;
            g_heapPool.Destroy();
            free(__ctrpf_heap);
            __ctrpf_heap = nullptr;
        }

        static bool     HeapInit(void)
        {
            if (__ctrpf_heap) return true;
            if (!__ctrpf_heap_size) return false;
            __ctrpf_heap = static_cast<u8 *>(malloc(__ctrpf_heap_size));
            if (!__ctrpf_heap) return false;

            MemBlock    *blk = MemBlock::Create(__ctrpf_heap, __ctrpf_heap_size);

            if (blk)
            {
                g_heapPool.AddBlock(blk);
                rbtree_init(&sAddrMap, addrMapNodeComparator);
                return true;
            }
            ReleaseIdleHeap();
            return false;
        }

        void    *MemAlign(size_t size, size_t alignment)
        {
            Lock    lock(_mutex);
            // Enforce minimum alignment
            if (alignment < 16)
                alignment = 16;
            if (!size || size > __ctrpf_heap_size || alignment > __ctrpf_heap_size)
                return nullptr;

            // Convert alignment to shift amount
            int shift;
            for (shift = 4; shift < 32; shift++)
            {
                if ((1U << shift) == alignment)
                    break;
            }
            if (shift == 32) // Invalid alignment
                return nullptr;

            // Initialize the pool if it is not ready
            if (!HeapInit())
                return nullptr;

            // Allocate the chunk
            MemChunk chunk;
            if (!g_heapPool.Allocate(chunk, size, shift))
            {
                ReleaseIdleHeap();
                return nullptr;
            }

            auto node = newNode(chunk);
            if (!node)
            {
                g_heapPool.Deallocate(chunk);
                ReleaseIdleHeap();
                return nullptr;
            }
            static_cast<void>(!rbtree_insert(&sAddrMap, &node->node));
            ++liveAllocations;
            return chunk.addr;
        }

        void    *Alloc(const size_t size)
        {
            return (MemAlign(size, 0x80));
        }

        void    *Realloc(void *ptr, const size_t size)
        {
            Lock    lock(_mutex);
            if (!__ctrpf_heap || !ptr || size > __ctrpf_heap_size) return nullptr;
            addrMapNode   *node = getNode(ptr);
            addrMapNode   *newnode;

            if (!node) return nullptr;

            MemChunk    &chunk = node->chunk;
            MemChunk    newChunk;

            // If new size is lower, we don't care
            if (size <= chunk.size)
                return chunk.addr;

            // Create a new chunk
            if (!g_heapPool.Allocate(newChunk, size, 4))
            {
                // Chunk creation failed, return nullptr and do nothing as realloc man says
                return nullptr;
            }

            // Create a new node
            newnode = newNode(newChunk);
            if (!newnode)
            {
                // The old chunk remains owned if allocating the new mapping fails.
                g_heapPool.Deallocate(newChunk);
                return nullptr;
            }
            static_cast<void>(!rbtree_insert(&sAddrMap, &newnode->node));

            // Copy the old chunk data to the new one
            std::memcpy(newChunk.addr, chunk.addr, chunk.size);

            // Free old chunk
            g_heapPool.Deallocate(chunk);

            // Free old node
            delNode(node);

            // Return the new address
            return newChunk.addr;
        }

        void    Free(void *ptr)
        {
            Lock    lock(_mutex);
            if (!__ctrpf_heap || !ptr) return;
            addrMapNode   *node = getNode(ptr);

            if (!node) return;

            // Free the chunk
            g_heapPool.Deallocate(node->chunk);

            // Free the node
            delNode(node);
            --liveAllocations;
            ReleaseIdleHeap();
        }

        size_t  SpaceFree(void)
        {
            Lock lock(_mutex);
            if (__ctrpf_heap) return g_heapPool.GetFreeSpace();
            // This query must not keep an idle reservation. Check whether the original
            // capacity can be obtained now. As with any such query, Alloc may still fail.
            if (!HeapInit()) return 0;
            const size_t bytes = g_heapPool.GetFreeSpace();
            ReleaseIdleHeap();
            return bytes;
        }
    }
}
