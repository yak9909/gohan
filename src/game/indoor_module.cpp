#include "game/indoor_module.hpp"
#include "game/memory.hpp"

namespace gohan::game::indoor_module {
namespace {
// 本体からこのモジュールへの取り込み口。読み込まれると、モジュールの中の決まった関数の番地が入る。
constexpr std::uintptr_t ImportSlot = 0x001504C8;
constexpr std::uint32_t UnloadedWord = 0x007B1428; // 読み込まれていない間の値（何もしない関数）
constexpr std::uint32_t ImportTarget = 0x052A4;    // 以下はモジュールの先頭からの位置
constexpr std::uint32_t EditorIn = 0x3D678, EditorNeutral = 0x3D1E4, EditorOut = 0x3D708;
constexpr std::uint32_t ButtonsIn = 0x3DC48, ButtonsOut = 0x3DCA0;
constexpr std::uint32_t EditorPointerLiteral = 0x2F384; // 画面のポインタの番地が入っている語
constexpr std::uint32_t EditorCalc = 52;                // 画面の中: 今の状態の毎フレームの関数
// 版の照合に使う、関数の先頭の語。
constexpr struct { std::uint32_t offset, word; } Words[] = {
    {EditorIn, 0xE92D4010}, {EditorNeutral, 0xE92D4FF1}, {EditorOut, 0xE92D4070},
    {ImportTarget, 0xE2801A01}, {ButtonsIn, 0xE92D4070}, {ButtonsOut, 0xE92D4070},
};
std::uint32_t seen = UnloadedWord;
std::uintptr_t base = 0;

std::uint32_t Word(std::uintptr_t address) { return *reinterpret_cast<const std::uint32_t *>(address); }
bool Known(std::uintptr_t at) {
    for (const auto &entry : Words)
        if (!memory::Readable(at + entry.offset, 4) || Word(at + entry.offset) != entry.word) return false;
    return true;
}
} // namespace

std::uintptr_t Base() {
    const auto word = Word(ImportSlot);
    if (word != seen) { // 読み込み直された時だけ照合する
        seen = word;
        base = word != UnloadedWord && word > ImportTarget && Known(word - ImportTarget) ? word - ImportTarget : 0;
    }
    return base;
}
bool EditorOpen() {
    const auto module = Base();
    if (!module) return false;
    const std::uintptr_t slot = Word(module + EditorPointerLiteral);
    if (!memory::Readable(slot, 4)) return false;
    const std::uintptr_t editor = Word(slot);
    if (!memory::IsHeapPointer(editor) || !memory::Readable(editor + EditorCalc, 4)) return false;
    const std::uintptr_t calc = Word(editor + EditorCalc);
    return calc == module + EditorIn || calc == module + ButtonsIn || calc == module + EditorNeutral ||
           calc == module + ButtonsOut;
}
} // namespace gohan::game::indoor_module
