#include "game/terrain_live.hpp"
#ifdef GOHAN_DEV
#include "core/trace.hpp"
#include "game/field_view.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/terrain.hpp"
#include "game/town_buildings.hpp"
#include <algorithm>

namespace gohan::game::terrain {
namespace {
using Address = std::uintptr_t;
constexpr Address Background = 0x0094A80C; // 屋外の背景の管理役。屋外でない間は 0
constexpr Address ShadowOwner = 0x0094A44C, ShadowTable = 0x0094A450; // 区画の影の管理役と、列ごとの表
constexpr Address DestroyCell = 0x004EBDD4;   // (区画) モデルと水の動きを捨てる
constexpr Address ReleaseHolder = 0x002F7330; // (置き場) ファイルの中身を捨てる。モデルより後に呼ぶ
constexpr Address BuildShadows = 0x007CC868;  // (影の管理役) 命令が空の区画の影を作る
constexpr Address FreeBlock = 0x00569B44;     // (入れ物, 番地)
constexpr Address AcreTable = 0x003044AC, AcreSource = 0x001C2558; // 区画の番号ごとの、マスの記録の元
constexpr CodeCheck Checks[] = {{DestroyCell, 28, 0x60FB4559}, {ReleaseHolder, 96, 0x5FEC6957}, {BuildShadows, 120, 0xB0307B66},
                                {0x007CD5A4, 84, 0x7D6625F0}, {FreeBlock, 16, 0x8CC1F8F9}, {AcreSource, 52, 0xD10B78F6},
                                {AcreTable, 84, 0xE03E05DE}, {0x006CF4A4, 56, 0xC04E7F5E}, {0x00260BE0, 176, 0x50556B87},
                                {generated::Field_MarkDirty_addr, 32, 0x4B1B7E54}};
// 背景の管理役の中。区画（モデルの実体）と、置き場（読み込んだファイル）は、どちらも 7 列ずつ並ぶ。
constexpr unsigned AllReady = 0x14, CellsAt = 0x2C, CellStride = 0xA8, CellRow = 0x498;
constexpr unsigned ModelsAt = 0x2054, HoldersAt = ModelsAt + 8, HolderStride = 0x108, HolderRow = 0x738;
constexpr unsigned ModelHeap = ModelsAt + 4, DisplayHeap = 0x52E8, ManagerBytes = 0x52EC;
constexpr unsigned HolderData = 8, HolderFileState = 0x1C + 0xE8;
constexpr std::uint8_t FileFailed = 4;
// 影の管理役の中。
constexpr unsigned ShadowTwoAtOnce = 0xE, ShadowAllocator = 0x14, ShadowHeap = 0x18, ShadowMade = 0x5B, ShadowColumns = 0x5C, ShadowRows = 0x60;
// 1 区画の影の命令の上限。村の区画の影は 6 メッシュまでで、1 メッシュは 1,024 バイトに収まる。
// ゲームは大きさを確かめずに書くので、これだけの空きが無ければ作らない。
constexpr std::uint32_t ShadowRoom = 6 * 1024 + 256;
constexpr std::uint32_t DisplaySpare = 0x4000; // モデルの実体の分として残っているべき空き

struct Shadow { std::uint32_t commands, words; };
bool ready = false;
Address manager = 0;                       // 替えている部屋。0 なら何も止めない
std::array<bool, Cells> held{};            // 読み込みを止めている区画
std::array<std::uint32_t, Cells> words{};  // 隠した影の、元の長さ
std::array<bool, Cells> bare{};            // 空きが足りず、影を作れなかった区画
Address bare_manager = 0;

std::uint32_t Word(Address at) { return *reinterpret_cast<const std::uint32_t *>(at); }
// ゲームの普通のヒープか。続いた空きは何バイトか（違えば 0）。
bool Known(Address heap) {
    using namespace generated;
    return memory::IsHeapPointer(heap) && memory::Readable(heap, 0x40) && Word(heap) == vtbl_sead_ExpHeap_addr;
}
std::uint32_t Contiguous(Address heap, int alignment = 4) {
    using namespace generated;
    if (!Known(heap)) return 0;
    return reinterpret_cast<sead_ExpHeap_getMaxAllocatableSize_t>(sead_ExpHeap_getMaxAllocatableSize_addr)(reinterpret_cast<SeadExpHeapPrefix *>(heap), alignment);
}
std::uint8_t &Byte(Address at) { return *reinterpret_cast<std::uint8_t *>(at); }
Address CellAt(unsigned cell) { return manager + CellsAt + CellRow * (cell / Width) + CellStride * (cell % Width); }
Address HolderAt(unsigned cell) { return manager + HoldersAt + HolderRow * (cell / Width) + HolderStride * (cell % Width); }
Address Owner() {
    const Address owner = Word(ShadowOwner);
    return memory::IsHeapPointer(owner) && memory::Readable(owner, ShadowRows + 4) ? owner : 0;
}
Shadow *ShadowOf(Address owner, unsigned cell) {
    const unsigned x = cell % Width, y = cell / Width;
    const Address table = Word(ShadowTable);
    if (!owner || !memory::IsHeapPointer(table) || x >= Word(owner + ShadowColumns) || y >= Word(owner + ShadowRows)) return nullptr;
    const Address row = Word(table + 4 * x);
    return memory::IsHeapPointer(row) ? reinterpret_cast<Shadow *>(row + 8 * y) : nullptr;
}
bool Gate(Address models, unsigned column, unsigned row) {
    return !manager || models != manager + ModelsAt || row >= Height || !held[At(column, row)];
}
void ForRoom(Address current) {
    if (bare_manager != current) { bare = {}; bare_manager = current; }
}
// bare の区画の影を作る。
void MakeShadows(Address owner) {
    // ゲームの関数は、空の区画を 1 回に 2 つまでしか見ず、影の無い区画もその数に入れる。数えるのをやめさせ、1 区画ずつ作らせる。
    const std::uint8_t two = Byte(owner + ShadowTwoAtOnce);
    Byte(owner + ShadowTwoAtOnce) = 0;
    for (unsigned cell = 0; cell < Cells; ++cell) {
        if (!bare[cell]) continue;
        Shadow *target = ShadowOf(owner, cell);
        if (!target || Contiguous(Word(owner + ShadowHeap)) < ShadowRoom) continue;
        for (unsigned other = 0; other < Cells; ++other) // 作らせない区画は、空でない事にしておく
            if (Shadow *s = other != cell && bare[other] ? ShadowOf(owner, other) : nullptr) s->words = 1;
        reinterpret_cast<void (*)(Address)>(BuildShadows)(owner);
        for (unsigned other = 0; other < Cells; ++other)
            if (Shadow *s = other != cell && bare[other] ? ShadowOf(owner, other) : nullptr) s->words = 0;
        bare[cell] = false;
    }
    Byte(owner + ShadowTwoAtOnce) = two;
}
// 影の無い区画が多いと、ゲームは用意をいつまでも終えられない。残りをここで作って、終わりにする。
bool ShadowsReady(Address current, Address owner) {
    if (Byte(owner + ShadowMade)) return true;
    ForRoom(current);
    for (unsigned cell = 0; cell < Cells; ++cell) if (const Shadow *s = ShadowOf(owner, cell); s && !s->words) bare[cell] = true;
    MakeShadows(owner);
    return Byte(owner + ShadowMade) != 0;
}
void Note(const char *tag, unsigned cell) {
    core::trace::Mark(tag, cell << 24 | (Contiguous(Word(manager + ModelHeap), 128) & 0xFFFFFF), Contiguous(Word(manager + DisplayHeap)));
}
} // namespace

bool LiveNative::Alive() { return manager && Word(Background) == manager; }
void LiveNative::Hide(CellList cells) {
    manager = Word(Background);
    held = {};
    field_view::SetLoadGate(Gate);
    const Address owner = Owner();
    for (const auto cell : cells) {
        held[cell] = true;
        Byte(CellAt(cell)) = 0; // 0 の区画は、描かれず、動かされない。読み込みは held が止める
        Shadow *shadow = ShadowOf(owner, cell);
        words[cell] = shadow ? shadow->words : 0;
        if (shadow) shadow->words = 0;
    }
}
void LiveNative::Show(CellList cells) {
    const Address owner = Owner();
    for (const auto cell : cells) {
        if (Shadow *shadow = ShadowOf(owner, cell)) shadow->words = words[cell];
        Byte(CellAt(cell)) = 1;
    }
}
void LiveNative::Destroy(CellList cells) {
    const Address owner = Owner();
    for (const auto cell : cells) {
        reinterpret_cast<void (*)(Address)>(DestroyCell)(CellAt(cell));
        reinterpret_cast<void (*)(Address)>(ReleaseHolder)(HolderAt(cell));
        // 影の命令は、描く時に写して使われるので、ここで返してよい。
        if (Shadow *shadow = ShadowOf(owner, cell); shadow && words[cell] && shadow->commands) {
            reinterpret_cast<void (*)(Address, std::uint32_t)>(FreeBlock)(owner + ShadowAllocator, shadow->commands);
            shadow->commands = 0;
        }
    }
}
bool LiveNative::Fits(std::uint32_t bytes) {
    return Contiguous(Word(manager + ModelHeap), 128) >= bytes + PerModel && Contiguous(Word(manager + DisplayHeap)) >= DisplaySpare;
}
void LiveNative::Allow(unsigned cell) {
    Note("区画を読む", cell);
    held[cell] = false;
}
CellState LiveNative::State(unsigned cell) {
    if (Byte(CellAt(cell))) {
        Note("区画ができた", cell);
        return CellState::Ready;
    }
    return Byte(HolderAt(cell) + HolderFileState) == FileFailed ? CellState::Failed : CellState::Waiting;
}
void LiveNative::Finish(CellList cells) {
    if (const Address owner = Owner()) {
        ForRoom(manager);
        for (const auto cell : cells) bare[cell] = true;
        MakeShadows(owner);
    }
    town::ForgetHeights();
    // 木・花・落ちている物は、作り直すと新しい高さに乗る。
    for (const auto cell : cells)
        for (unsigned y = 0; y < TilesPerAcre; ++y) for (unsigned x = 0; x < TilesPerAcre; ++x)
            reinterpret_cast<void (*)(unsigned, unsigned, unsigned)>(generated::Field_MarkDirty_addr)(cell % Width * TilesPerAcre + x, cell / Width * TilesPerAcre + y, 1);
}
void LiveNative::Forget() {
    field_view::SetLoadGate(nullptr);
    manager = 0;
    held = {};
}

bool WireLive() { return ready = VerifyNative(Checks); }
void ShutdownLive() {
    LiveNative::Forget();
    ready = false;
}
void StepLive() {
    if (manager && Word(Background) != manager) LiveNative::Forget();
}
ReloadWhy CanLive(const Map &now, const Map &map) {
    if (!ready || !field_view::CanGate()) return ReloadWhy::Unsupported;
    const Address current = Word(Background), owner = Owner();
    if (manager || field_view::FlatChanging() || !memory::IsHeapPointer(current) || !memory::Readable(current, ManagerBytes) || !Byte(current + AllReady)) return ReloadWhy::Cells;
    if (!Known(Word(current + ModelHeap)) || !Known(Word(current + DisplayHeap)) || !owner || !Known(Word(owner + ShadowHeap))) return ReloadWhy::Heaps;
    unsigned here = 0;
    if (!PlayerCell(here) || now[here] != map[here]) return ReloadWhy::Player;
    for (unsigned i = 0; i < Cells; ++i)
        if (now[i] != map[i] && Cautions(i, now[i], map[i], Kind)) return ReloadWhy::Passage;
    // 建物の高さは、作る時に決まる。高さの変わる所にあれば、部屋ごと作り直す。
    town::Slot slots[town::Slots];
    if (!town::ReadSlots(slots)) return ReloadWhy::Unsupported;
    const Address table = reinterpret_cast<Address (*)()>(AcreTable)();
    for (const auto &slot : slots) {
        const unsigned x = slot.x / TilesPerAcre, y = slot.y / TilesPerAcre;
        if (slot.id >= town::EmptyId || x >= Width || y >= Height || now[At(x, y)] == map[At(x, y)]) continue;
        const auto source = reinterpret_cast<const std::uint8_t *(*)(Address, unsigned)>(AcreSource);
        const auto *before = source(table, now[At(x, y)]), *after = source(table, map[At(x, y)]);
        if (!before || !after || town::IsBridge(slot.id) || !SameHeight(before, after, slot.x % TilesPerAcre, slot.y % TilesPerAcre)) return ReloadWhy::Building;
    }
    return ShadowsReady(current, owner) ? ReloadWhy::None : ReloadWhy::Shadows;
}
LiveRoom ReadLiveRoom() {
    LiveRoom room;
    const Address current = Word(Background), owner = Owner();
    if (memory::IsHeapPointer(current) && memory::Readable(current, ManagerBytes)) {
        room.models = Contiguous(Word(current + ModelHeap), 128);
        room.display = Contiguous(Word(current + DisplayHeap));
        room.cells_ready = Byte(current + AllReady);
        if (bare_manager == current) room.bare = unsigned(std::count(bare.begin(), bare.end(), true));
    }
    if (owner) {
        room.shadows = Contiguous(Word(owner + ShadowHeap));
        room.shadows_ready = Byte(owner + ShadowMade);
        room.two_at_once = Byte(owner + ShadowTwoAtOnce);
    }
    return room;
}
} // namespace gohan::game::terrain
#endif
