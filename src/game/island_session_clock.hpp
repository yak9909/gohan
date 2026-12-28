#pragma once
#include <cstdint>

namespace gohan::game::island_sessions {
// 通常検索の間隔を測る単調時計。32bitの差で周回も扱う。
std::uint32_t Milliseconds();
}
