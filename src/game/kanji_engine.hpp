#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// 本体のソフトウェアキーボードが使う漢字変換のコードを、プラグインの領域に置き直して呼ぶ。
// ここは領域の中身の計算だけ。ファイル・確保・スレッドは kanji_service が持つ。
namespace gohan::game::kanji {
inline constexpr std::uint32_t DictionaryBytes = 2045891, SourceBytes = 471668, CodeBytes = 770048;
// 連続配置の試験用の位置。製品では各領域を独立して確保する。
// 圧縮されたコードは展開が済めば要らないので、後で使う文脈の場所に読む。
inline constexpr std::uint32_t ImageOffset = 0x200000, ImageBytes = 0xC6000;
// 最後の代替配置だけ、既知の辞書ファイル全体と32 KiBの作業余白を確保する。
// 6本の辞書をすべて残し、詰め直しの上限を実装側でも検査する。
inline constexpr std::uint32_t CompactDictionaryBytes = (DictionaryBytes + 32 * 1024 + 15) & ~15u;
// 全6辞書の前置・整列、見出し6個、作業欄3個までを含む上限。
inline constexpr std::uint32_t DictionaryHandleBytes = 64, DictionaryWorkBytes = 6236;
inline constexpr std::uint32_t DictionaryUpperBytes = DictionaryBytes + 6*7 + 3 + 6*DictionaryHandleBytes + 3*DictionaryWorkBytes;
// 第三配置でも不足する時は上限に4 KiBの余白を残す。辞書の中身・作業欄は変えない。
inline constexpr std::uint32_t TightDictionaryBytes = (DictionaryUpperBytes + 4096 + 15) & ~15u;
static_assert(TightDictionaryBytes >= DictionaryUpperBytes && TightDictionaryBytes < CompactDictionaryBytes &&
              CompactDictionaryBytes < ImageOffset);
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
struct Region {
    std::uint8_t *bytes = nullptr;
    std::uint32_t address = 0;
};
struct Arena {
    Region dictionary, image, context, stack, output;
    std::uint32_t dictionary_capacity = ImageOffset;
    Arena() = default;
    // 連続した領域を使う試験・検証用。変換処理はこの配置を前提にしない。
    Arena(std::uint8_t *bytes, std::uint32_t address)
        : dictionary{bytes, address}, image{bytes + ImageOffset, address + ImageOffset},
          context{bytes + ContextOffset, address + ContextOffset}, stack{bytes + StackOffset, address + StackOffset},
          output{bytes + OutputOffset, address + OutputOffset} {}
};
// 要求サイズは旧版の全容量を保持し、圧縮コード読込みも文脈へ置く。イメージのページ境界と
// エンジンのスタックの整列を保持したまま、空いている個々の塊に配置する。
struct RegionRequest { std::uint32_t bytes, alignment; Region Arena::*member; };
inline constexpr RegionRequest RegionRequests[] = {
    {ImageOffset, 16, &Arena::dictionary}, {ContextBytes + StackBytes, 16, &Arena::context},
    {ImageBytes, 4096, &Arena::image},
    {sizeof(Output), 16, &Arena::output},
};
// 文脈とスタックの一体確保ができない時だけ、同じ大きさを別々に取る。
inline constexpr RegionRequest SplitRequests[] = {
    {ImageOffset, 16, &Arena::dictionary}, {ContextBytes, 16, &Arena::context},
    {ImageBytes, 4096, &Arena::image}, {StackBytes, 16, &Arena::stack}, {sizeof(Output), 16, &Arena::output},
};
inline constexpr RegionRequest CompactRequests[] = {
    {CompactDictionaryBytes, 16, &Arena::dictionary}, {ContextBytes, 16, &Arena::context},
    {ImageBytes, 4096, &Arena::image}, {StackBytes, 16, &Arena::stack}, {sizeof(Output), 16, &Arena::output},
};
inline constexpr RegionRequest TightRequests[] = {
    {TightDictionaryBytes, 16, &Arena::dictionary}, {ContextBytes, 16, &Arena::context},
    {ImageBytes, 4096, &Arena::image}, {StackBytes, 16, &Arena::stack}, {sizeof(Output), 16, &Arena::output},
};
inline constexpr std::uint32_t ResidentBytes = ImageOffset + ContextBytes + ImageBytes + StackBytes + sizeof(Output);
inline constexpr std::uint32_t CompactResidentBytes = ResidentBytes - ImageOffset + CompactDictionaryBytes;
inline constexpr std::uint32_t TightResidentBytes = ResidentBytes - ImageOffset + TightDictionaryBytes;
struct Allocator {
    void *context;
    Region (*allocate)(void *, std::uint32_t bytes, std::uint32_t alignment);
    void (*release)(void *, Region);
};
// 部分的な確保失敗でも全て返す。作業中は移動・再確保しない。呼出側が仕事の終了を確認して返す。
class Storage {
  public:
    Storage() = default;
    Storage(const Storage &) = delete;
    Storage &operator=(const Storage &) = delete;
    bool Acquire(const Allocator &allocator) {
        if (used_) return false;
        peak_ = 0;
        return AcquireLayout(allocator, Layout::Combined) == Allocation::Ok;
    }
    // 通常4領域、同容量の5領域、辞書の余白だけを段階的に減らした5領域の順。
    // 容量不足以外の異常では再試行しない。各失敗で全領域を返してから次を確保する。
    bool AcquireForInput(const Allocator &allocator) {
        if (used_) return false;
        peak_ = 0;
        auto result = AcquireLayout(allocator, Layout::Combined);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, Layout::Split);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, Layout::Compact);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, Layout::Tight);
        return result == Allocation::Ok;
    }
    void Release(const Allocator &allocator) {
        const auto requests = Requests(layout_);
        for (std::size_t i = requests.size(); i; --i) {
            auto &region = arena_.*requests[i - 1].member;
            if (region.bytes) allocator.release(allocator.context, region);
            region = {};
        }
        arena_.stack = {};
        used_ = 0;
        layout_ = Layout::Combined;
        arena_.dictionary_capacity = ImageOffset;
    }
    Arena View() const { return arena_; }
    std::uint32_t Used() const { return used_; }
    std::uint32_t Peak() const { return peak_; }
    unsigned Blocks() const { return used_ ? (layout_ == Layout::Combined ? 4u : 5u) : 0u; }
  private:
    enum class Allocation { Ok, NoSpace, Invalid };
    enum class Layout { Combined, Split, Compact, Tight };
    static std::span<const RegionRequest> Requests(Layout layout) {
        if (layout == Layout::Tight) return TightRequests;
        if (layout == Layout::Compact) return CompactRequests;
        if (layout == Layout::Split) return SplitRequests;
        return RegionRequests;
    }
    Allocation AcquireLayout(const Allocator &allocator, Layout layout) {
        layout_ = layout;
        arena_.dictionary_capacity = layout == Layout::Tight ? TightDictionaryBytes :
            layout == Layout::Compact ? CompactDictionaryBytes : ImageOffset;
        for (const auto &request : Requests(layout)) {
            auto &region = arena_.*request.member;
            region = allocator.allocate(allocator.context, request.bytes, request.alignment);
            if (!region.bytes) { Release(allocator); return Allocation::NoSpace; }
            used_ += request.bytes;
            if (used_ > peak_) peak_ = used_;
            if (!region.address || (region.address & (request.alignment - 1)) ||
                (reinterpret_cast<std::uintptr_t>(region.bytes) & (request.alignment - 1)) ||
                region.address > UINT32_MAX - request.bytes) { Release(allocator); return Allocation::Invalid; }
        }
        // 通常配置は細かい空き（CTRPFの予約跡など）を分断しない。失敗した時だけ独立したスタックを使う。
        if (layout == Layout::Combined) arena_.stack = {arena_.context.bytes + ContextBytes, arena_.context.address + ContextBytes};
        return Allocation::Ok;
    }
    Arena arena_{};
    std::uint32_t used_ = 0, peak_ = 0;
    Layout layout_ = Layout::Combined;
};
struct Usage {
    std::uint32_t dictionary_bytes = 0, stack_peak_bytes = 0;
};
struct Machine {
    std::int32_t (*call)(std::uint32_t entry, std::uint32_t stack_top, const std::uint32_t *arguments); // 引数は 6 語
    void (*sync)(); // 書いたコードを実行できるようにする
};

std::uint32_t Crc32(std::span<const std::uint8_t> bytes);
// 末尾から解く圧縮形式。大きさが output と一致しない物・範囲を外れる物は false。
bool Unpack(std::span<const std::uint8_t> source, std::span<std::uint8_t> output);
// 辞書と圧縮されたコードを読み込んだ領域を、変換を呼べる状態にする。1 回だけ。
Failure Prepare(Arena arena, const Expected &expected, const Machine &machine, Usage *usage = nullptr);
// 用意の済んだ領域で変換し、候補を Results に並べる。
Failure Convert(Arena arena, std::span<const char16_t> reading, const Machine &machine, Usage *usage = nullptr);
const Output &Results(Arena arena);
} // namespace gohan::game::kanji
