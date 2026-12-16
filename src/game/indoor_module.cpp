#include "game/indoor_module.hpp"
#include "game/memory.hpp"
#include <span>

namespace gohan::game::indoor_module {
namespace {
constexpr std::uint32_t UnloadedWord = 0x007B1428; // 読み込まれていない間の値（何もしない関数）
constexpr std::uint32_t EditorIn = 0x3D678, EditorReady = 0x3D1E4, EditorOut = 0x3D708;
constexpr std::uint32_t ButtonsIn = 0x3DC48, ButtonsOut = 0x3DCA0;
constexpr std::uint32_t EditorPointerLiteral = 0x2F384; // 画面のポインタの番地が入っている語
constexpr std::uint32_t RangePoints = 128200 + 424;     // 画面の中: 範囲選択の指の始点と今の点（float 4 つ）
constexpr std::uint32_t EditorCalc = 52;                // 画面の中: 今の状態の毎フレームの関数

std::uint32_t Word(std::uintptr_t address) { return *reinterpret_cast<const std::uint32_t *>(address); }

struct Check { std::uint32_t offset, word; }; // 版の照合に使う、関数の先頭の語
// 本体からモジュールへの取り込み口。読み込まれると、モジュールの中の決まった関数の番地が入る。
struct Module {
    std::uintptr_t slot;
    std::uint32_t target; // 取り込み口が指す関数の、モジュールの先頭からの位置
    std::span<const Check> checks;
    std::uint32_t seen = UnloadedWord;
    std::uintptr_t base = 0;

    bool Known(std::uintptr_t at) const {
        for (const auto &entry : checks)
            if (!memory::Readable(at + entry.offset, 4) || Word(at + entry.offset) != entry.word) return false;
        return true;
    }
    std::uintptr_t Resolve() {
        const auto word = Word(slot);
        if (word != seen) { // 読み込み直された時だけ照合する
            seen = word;
            base = word != UnloadedWord && word > target && Known(word - target) ? word - target : 0;
        }
        return base;
    }
};
constexpr std::uint32_t IndoorTarget = 0x052A4, FurnitureTarget = 0x1CF44;
constexpr Check IndoorChecks[] = {
    {EditorIn, 0xE92D4010}, {EditorReady, 0xE92D4FF1}, {EditorOut, 0xE92D4070},
    {IndoorTarget, 0xE2801A01}, {ButtonsIn, 0xE92D4070}, {ButtonsOut, 0xE92D4070},
    {editor_code::ChipDrag, 0xE92D41F0}, {editor_code::ChipDrop, 0xE92D40F0},
    {editor_code::ChipOut, 0xE92D4038}, {editor_code::ChangeState, 0xE92D47F0},
    {editor_code::ChipSetup, 0xE92D4070}, {editor_code::ChipRestoreRoot, 0xE92D4070},
    // 範囲選択の指の処理と、その中の 4 つの欄を消す命令。
    {0xAAF0, 0xE92D4010}, {0xAB30, 0xED848A6A}, {0xAB34, 0xED848A6B}, {0xAB38, 0xED848A6C}, {0xAB3C, 0xED848A6D},
};
constexpr Check FurnitureChecks[] = {
    {furniture_code::RecordGet, 0xE1D000F0}, {furniture_code::RecordIsAlive, 0xE92D4010}, {FurnitureTarget, 0xE92D41F0},
};
Module indoor{0x001504C8, IndoorTarget, IndoorChecks};
Module furniture{0x001501B8, FurnitureTarget, FurnitureChecks};
} // namespace

std::uintptr_t Base() { return indoor.Resolve(); }
std::uintptr_t FurnitureBase() { return furniture.Resolve(); }
std::uintptr_t Editor() {
    const auto module = Base();
    if (!module) return 0;
    const std::uintptr_t slot = Word(module + EditorPointerLiteral);
    if (!memory::Readable(slot, 4)) return 0;
    const std::uintptr_t editor = Word(slot);
    return memory::IsHeapPointer(editor) && memory::Readable(editor + EditorCalc, 4) ? editor : 0;
}
bool EditorOpen() {
    const auto editor = Editor();
    if (!editor) return false;
    const auto calc = Word(editor + EditorCalc) - Base();
    return calc == EditorIn || calc == ButtonsIn || calc == EditorReady || calc == ButtonsOut;
}
bool EditorNeutral() {
    const auto editor = Editor();
    return editor && Word(editor + EditorCalc) - Base() == EditorReady;
}
void CancelRangeTouch() {
    if (!EditorNeutral()) return;
    auto *points = reinterpret_cast<std::uint32_t *>(Editor() + RangePoints);
    for (unsigned i = 0; i < 4; ++i) points[i] = 0;
}
} // namespace gohan::game::indoor_module
