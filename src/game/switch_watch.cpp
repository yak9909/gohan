#include "game/switch_watch.hpp"
#ifdef GOHAN_DEV
#include "game/memory.hpp"
#include <cstring>

namespace gohan::game::switch_watch {
namespace {
struct Live {
    static bool Ok(std::uint32_t address, unsigned bytes) { return memory::Readable(address, bytes); }
    static std::uint32_t Read(std::uint32_t address, unsigned bytes) {
        std::uint32_t value = 0;
        std::memcpy(&value, reinterpret_cast<const void *>(std::uintptr_t(address)), bytes);
        return value;
    }
};
} // namespace
bool Read(Sample &out) { return Take(Live{}, out); }
} // namespace gohan::game::switch_watch
#endif
