#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

// 本体のソフトウェアキーボードが使う漢字変換のコードを、プラグインの領域に置き直して呼ぶ。
// ここは領域の中身の計算だけ。ファイル・確保・スレッドは kanji_service が持つ。
namespace gohan::game::kanji {
inline constexpr std::uint32_t DictionaryBytes = 2045891, SourceBytes = 471668, CodeBytes = 770048;
// 領域の並び: 辞書 / 展開したコード / 文脈 / エンジンのスタック / 結果。圧縮されたコードは展開が済めば要らないので、後で使う文脈の場所に読む。
inline constexpr std::uint32_t ImageOffset = 0x200000, ImageBytes = 0xC6000;
inline constexpr std::uint32_t ContextOffset = ImageOffset + ImageBytes, ContextBytes = 0x100000;
inline constexpr std::uint32_t StackOffset = ContextOffset + ContextBytes, StackBytes = 0x10000;
inline constexpr std::uint32_t SourceOffset = ContextOffset, SourceCapacity = ContextBytes;
inline constexpr std::uint32_t OutputOffset = StackOffset + StackBytes;
inline constexpr std::uint32_t ArenaBytes = 0x3DF000;
inline constexpr std::size_t MaxCandidates = 300, TextUnits = 56; // 1 件は 55 字まで＋終端

struct Relocation { std::uint32_t site, value; };
// 受け付ける版。試験では合成した中身の値を渡す。
struct Expected {
    std::uint32_t source_bytes, code_bytes, code_crc;
    std::span<const Relocation> relocations;
};
struct Output {
    std::uint32_t count;
    bool complete; // 全部の候補を並べ終えた（false は上限で切れた）
    char16_t input[TextUnits];
    std::uint16_t lengths[MaxCandidates];
    char16_t text[MaxCandidates][TextUnits];
};
static_assert(DictionaryBytes <= ImageOffset && SourceBytes <= SourceCapacity && CodeBytes <= ImageBytes);
static_assert(OutputOffset + sizeof(Output) <= ArenaBytes);

// 失敗した所。番号は通知に出すので変えない。
enum class Failure : std::uint8_t {
    None, Allocate, Dictionary, Code, Input, Unpack, Identity, Layout, Relocation, Initialize, Convert, Stack
};
// bytes は領域の実体、address はエンジンから見た先頭の番地（PC の試験では別の値になる）。
struct Arena {
    std::uint8_t *bytes;
    std::uint32_t address;
};
struct Machine {
    std::int32_t (*call)(std::uint32_t entry, std::uint32_t stack_top, const std::uint32_t *arguments); // 引数は 6 語
    void (*sync)(); // 書いたコードを実行できるようにする
};

std::uint32_t Crc32(std::span<const std::uint8_t> bytes);
// 末尾から解く圧縮形式。大きさが output と一致しない物・範囲を外れる物は false。
bool Unpack(std::span<const std::uint8_t> source, std::span<std::uint8_t> output);
// 辞書と圧縮されたコードを読み込んだ領域を、変換を呼べる状態にする。1 回だけ。
Failure Prepare(Arena arena, const Expected &expected, const Machine &machine);
// 用意の済んだ領域で変換し、候補を Results に並べる。
Failure Convert(Arena arena, std::span<const char16_t> reading, const Machine &machine);
const Output &Results(Arena arena);
} // namespace gohan::game::kanji
