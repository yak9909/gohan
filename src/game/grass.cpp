#include "game/grass.hpp"
#ifdef GOHAN_DEV
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include <algorithm>
#include <cstring>

namespace gohan::game::grass {
namespace {
using Address = std::uintptr_t;
constexpr Address WriteCell = 0x006A21FC, ReadCell = 0x00317E80, MostFor = 0x005CD3D8, AttributeAt = 0x00315688;
constexpr CodeCheck Checks[] = {{WriteCell, 16, 0x94D9D5BF}, {ReadCell, 16, 0x962B38CA}, {MostFor, 16, 0xBA9EA14C}, {AttributeAt, 16, 0x4CF5611E},
                                {generated::Field_GetMapManager_addr, 16, 0x3193F0A9}, {generated::Field_WorldToCellXZ_addr, 16, 0x08A6E646}};
constexpr unsigned GridField = 0x28, Bytes = Side * Side;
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
void Show(const Grid &grid) {
    // 描画はメモリの中身を読む。CPU の書き込みを、次の描画までに書き戻させる。
    reinterpret_cast<generated::GpuCache_QueueFlushRange_t>(generated::GpuCache_QueueFlushRange_addr)(grid.data, Bytes);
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
    Show(grid);
    return Result::Ok;
}
Result PaintAll(unsigned value, Painted &painted) {
    std::vector<Cell> cells;
    cells.reserve(Bytes);
    for (int z = 0; z < Side; ++z) for (int x = 0; x < Side; ++x) cells.push_back({x, z});
    return Paint(cells, value, painted);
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
