#include "game/grass.hpp"
#ifdef GOHAN_DEV
#include "game/generated/api.hpp"
#include "game/grass_copies.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <3ds.h>
#include <algorithm>
#include <cstring>

namespace gohan::game::grass {
namespace {
using Address = std::uintptr_t;
constexpr Address WriteCell = 0x006A21FC, ReadCell = 0x00317E80, MostFor = 0x005CD3D8, AttributeAt = 0x00315688;
constexpr Address OutdoorView = 0x0094A80C; // 屋外の描画の管理役。区画のモデルの置き場を持つ
constexpr Address QueueCopy = 0x007B0044;   // GPU の仕事の列に「メモリから VRAM へ写す」を足す
constexpr CodeCheck Checks[] = {{WriteCell, 16, 0x94D9D5BF}, {ReadCell, 16, 0x962B38CA}, {MostFor, 16, 0xBA9EA14C}, {AttributeAt, 16, 0x4CF5611E}, {QueueCopy, 32, 0xA21954E1},
                                {generated::Field_GetMapManager_addr, 16, 0x3193F0A9}, {generated::Field_WorldToCellXZ_addr, 16, 0x08A6E646}};
constexpr unsigned GridField = 0x28;
struct Grid { std::uint8_t *data; int width, height; };
bool ready = false;
std::vector<std::uint8_t> before; // 塗る前の全体
const std::uint8_t *before_grid = nullptr;
std::uint32_t before_room = 0;

std::uint32_t Room() { return *reinterpret_cast<const std::uint8_t *>(generated::g_CurrentRoomId_addr); }
bool Current(Grid &grid) {
    if (!ready) return false;
    const auto manager = Address(reinterpret_cast<generated::Field_GetMapManager_t>(generated::Field_GetMapManager_addr)());
    if (!memory::IsHeapPointer(manager) || !memory::Readable(manager + GridField, 4)) return false;
    const auto data = *reinterpret_cast<const std::uint32_t *>(manager + GridField);
    if (!memory::IsHeapPointer(data) || !memory::Readable(data, Bytes)) return false;
    grid = {reinterpret_cast<std::uint8_t *>(data), Side, Side};
    return true;
}
bool Inside(Cell c) { return c.x >= 0 && c.x < Side && c.z >= 0 && c.z < Side; }
unsigned Most(Cell c) {
    const auto attribute = reinterpret_cast<unsigned (*)(int, int, int)>(AttributeAt)(c.x, c.z, 1);
    return reinterpret_cast<unsigned (*)(unsigned)>(MostFor)(attribute) & 0xFF;
}
struct Live {
    static bool Ok(std::uint32_t at, std::uint32_t bytes) { return !(at & 3) && memory::IsHeapPointer(at) && memory::Readable(at, bytes); }
    static std::uint32_t Word(std::uint32_t at) { return *reinterpret_cast<const std::uint32_t *>(at); }
};
// 地面が描くのは、区画ごとに VRAM へ写した表。書き替えた表を、同じ所へ写し直す。戻り値は写した区画の数。
unsigned Show(const Grid &grid) {
    const auto source = std::uint32_t(Address(grid.data));
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, source, Bytes); // 写すのは GPU なので、先にメモリまで届かせる
    unsigned count = 0;
    EachCopy(Live{}, *reinterpret_cast<const std::uint32_t *>(OutdoorView), source, Side, [&](std::uint32_t copy) {
        reinterpret_cast<int (*)(std::uint32_t, std::uint32_t, std::uint32_t)>(QueueCopy)(source, copy, Bytes);
        ++count;
    });
    return count;
}
bool Remember(const Grid &grid) {
    before.assign(grid.data, grid.data + Bytes);
    before_grid = grid.data;
    before_room = Room();
    return before.size() == Bytes;
}
void Write(Grid &grid, Cell c, unsigned value, Painted &painted) {
    if (!Inside(c)) return;
    const unsigned most = Most(c);
    if (!most) { ++painted.barren; return; }
    reinterpret_cast<unsigned (*)(Grid *, unsigned, unsigned, unsigned)>(WriteCell)(&grid, unsigned(c.x), unsigned(c.z), std::min(value, most));
    ++painted.cells;
}
} // namespace

bool Wire() { return ready = VerifyNative(Checks); }
bool Ready() { Grid grid; return Current(grid); }
bool CellAt(const float *world, Cell &cell) {
    if (!ready) return false;
    reinterpret_cast<generated::Field_WorldToCellXZ_t>(generated::Field_WorldToCellXZ_addr)(&cell.x, &cell.z, world);
    return Inside(cell);
}
bool Read(Cell cell, unsigned &value, unsigned &most) {
    Grid grid;
    if (!Inside(cell) || !Current(grid)) return false;
    value = reinterpret_cast<unsigned (*)(const Grid *, unsigned, unsigned)>(ReadCell)(&grid, unsigned(cell.x), unsigned(cell.z)) & 0xFF;
    most = Most(cell);
    return true;
}
Result Paint(const std::vector<Cell> &cells, unsigned value, Painted &painted) {
    painted = {};
    if (!ready) return Result::Unsupported;
    Grid grid;
    if (!Current(grid)) return Result::NotReady;
    if (!Remember(grid)) return Result::Failed;
    for (const auto c : cells) Write(grid, c, value, painted);
    painted.shown = Show(grid);
    return Result::Ok;
}
Result PaintAll(unsigned value, Painted &painted) {
    std::vector<Cell> cells;
    cells.reserve(Bytes);
    for (int z = 0; z < Side; ++z) for (int x = 0; x < Side; ++x) cells.push_back({x, z});
    return Paint(cells, value, painted);
}
bool Copy(std::span<std::uint8_t, Bytes> cells, std::span<std::uint8_t, Bytes> most) {
    Grid grid;
    if (!Current(grid)) return false;
    std::memcpy(cells.data(), grid.data, Bytes);
    std::memset(most.data(), 0, Bytes);
    for (int z = 0; z < TownHeight; ++z) for (int x = 0; x < TownWidth; ++x) most[std::size_t(Index(x, z))] = std::uint8_t(Most({x, z}));
    // 並びが思っている物と違えば使わない。
    for (const Cell c : {Cell{1, 0}, Cell{0, 1}, Cell{37, 22}, Cell{90, 61}, Cell{111, 95}})
        if ((reinterpret_cast<unsigned (*)(const Grid *, unsigned, unsigned)>(ReadCell)(&grid, unsigned(c.x), unsigned(c.z)) & 0xFF) != cells[std::size_t(Index(c.x, c.z))]) return false;
    return true;
}
Result Store(std::span<const std::uint8_t, Bytes> from, std::span<const std::uint8_t, Bytes> to, Painted &painted) {
    painted = {};
    if (!ready) return Result::Unsupported;
    Grid grid;
    if (!Current(grid)) return Result::NotReady;
    for (std::size_t i = 0; i < std::size_t(Bytes); ++i) if (from[i] != to[i]) { grid.data[i] = to[i]; ++painted.cells; }
    painted.shown = Show(grid);
    return Result::Ok;
}
bool Keep(std::span<const std::uint8_t, Bytes> old) {
    Grid grid;
    if (!Current(grid) || !Remember(grid)) return false;
    std::memcpy(before.data(), old.data(), Bytes);
    return true;
}
Result Undo() {
    if (!ready) return Result::Unsupported;
    Grid grid;
    if (!Current(grid) || before.size() != Bytes || before_grid != grid.data || before_room != Room()) return Result::NotReady;
    std::memcpy(grid.data, before.data(), Bytes);
    Show(grid);
    std::vector<std::uint8_t>().swap(before);
    return Result::Ok;
}
void Shutdown() { ready = false; std::vector<std::uint8_t>().swap(before); }
} // namespace gohan::game::grass
#endif
