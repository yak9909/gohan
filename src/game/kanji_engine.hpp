#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// 本体のソフトウェアキーボードが使う漢字変換のコードを、プラグインの領域に置き直して呼ぶ。
// ここは領域の中身の計算だけ。ファイル・確保・スレッドは kanji_service が持つ。
namespace gohan::game::romfs { struct Reader; }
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
// さらに不足する場合も、全辞書と作業欄の計算上限から256B以上の余白は残す。
inline constexpr std::uint32_t LeanDictionaryBytes = (DictionaryUpperBytes + 256 + 15) & ~15u;
static_assert(LeanDictionaryBytes >= DictionaryUpperBytes + 256 && LeanDictionaryBytes < TightDictionaryBytes);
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
// 1ファイルは内部の相対番地があるので分割しない。6本の独立した領域へ置く場合の表。
inline constexpr unsigned DictionaryCount = 6;
struct DictionarySlice { std::uint32_t offset = 0, bytes = 0; bool operator==(const DictionarySlice &) const = default; };
using DictionaryLayout = std::array<DictionarySlice, DictionaryCount>;
constexpr bool DictionaryNeedsWork(unsigned i) { return i == 1 || i == 4 || i == 5; }
constexpr std::uint32_t PieceBytes(unsigned i, std::uint32_t bytes) {
    return ((bytes + 7u) & ~3u) + DictionaryHandleBytes + (DictionaryNeedsWork(i) ? DictionaryWorkBytes : 0);
}
inline bool ValidDictionaryLayout(const DictionaryLayout &layout) {
    for (unsigned i = 0; i < DictionaryCount; ++i) {
        const auto a = layout[i];
        if (a.bytes < 0x68 || a.offset > DictionaryBytes || a.bytes > DictionaryBytes - a.offset) return false;
        for (unsigned j = 0; j < i; ++j) {
            const auto b = layout[j];
            if (a.offset < b.offset + b.bytes && b.offset < a.offset + a.bytes) return false;
        }
    }
    return true;
}
struct DictionaryPieces {
    DictionaryLayout layout{};
    std::array<Region, DictionaryCount> region{};
    bool verified = false;
};
struct Arena {
    Region dictionary, image, context, stack, output;
    std::uint32_t dictionary_capacity = ImageOffset;
    DictionaryPieces *pieces = nullptr;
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
inline constexpr std::uint32_t ResidentBytes = ImageOffset + ContextBytes + ImageBytes + StackBytes + sizeof(Output);
inline constexpr std::uint32_t CompactResidentBytes = ResidentBytes - ImageOffset + CompactDictionaryBytes;
inline constexpr std::uint32_t TightResidentBytes = ResidentBytes - ImageOffset + TightDictionaryBytes;
inline constexpr std::uint32_t LeanResidentBytes = ResidentBytes - ImageOffset + LeanDictionaryBytes;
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
        return AcquireLayout(allocator, false, ImageOffset) == Allocation::Ok;
    }
    // 通常4領域、同容量の5領域、辞書の余白だけを段階的に減らした5領域の順。
    // 容量不足以外の異常では再試行しない。各失敗で全領域を返してから次を確保する。
    bool AcquireForInput(const Allocator &allocator) {
        if (used_) return false;
        peak_ = 0;
        exhausted_ = false;
        auto result = AcquireLayout(allocator, false, ImageOffset);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, true, ImageOffset);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, true, CompactDictionaryBytes);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, true, TightDictionaryBytes);
        if (result == Allocation::NoSpace) result = AcquireLayout(allocator, true, LeanDictionaryBytes);
        exhausted_ = result == Allocation::NoSpace;
        return result == Allocation::Ok;
    }
    // 容量不足の時だけ、読取済みの辞書ファイル表で各辞書を独立して配置する。
    bool CanScatter() const { return exhausted_ && !used_; }
    bool AcquireScattered(const Allocator &allocator, const DictionaryLayout &layout) {
        if (!CanScatter()) return false;
        exhausted_ = false;
        if (!ValidDictionaryLayout(layout)) return false;
        pieces_.layout = layout;
        arena_.pieces = &pieces_;
        arena_.dictionary_capacity = 0;
        struct Request { std::uint32_t bytes, alignment; unsigned index; };
        std::array<Request, DictionaryCount + 4> requests{};
        for (unsigned i = 0; i < DictionaryCount; ++i)
            requests[i] = {PieceBytes(i, layout[i].bytes), 16, i};
        for (unsigned i = 0; i < 4; ++i)
            requests[DictionaryCount + i] = {SplitRequests[i + 1].bytes, SplitRequests[i + 1].alignment, DictionaryCount + i};
        // 大きい要求から。空きの小さい塊は小さい辞書・候補等まで残す。
        std::sort(requests.begin(), requests.end(), [](const Request &a, const Request &b) {
            return a.bytes > b.bytes || (a.bytes == b.bytes && a.alignment > b.alignment);
        });
        for (const auto &request : requests) {
            auto &region = ScatteredRegion(request.index);
            region = allocator.allocate(allocator.context, request.bytes, request.alignment);
            if (!region.bytes) { Release(allocator); return false; }
            order_[count_++] = static_cast<std::uint8_t>(request.index);
            used_ += request.bytes;
            peak_ = std::max(peak_, used_);
            if (!ValidRegion(region, request.bytes, request.alignment)) { Release(allocator); return false; }
        }
        return true;
    }
    void Release(const Allocator &allocator) {
        exhausted_ = false;
        if (arena_.pieces) {
            while (count_) {
                auto &region = ScatteredRegion(order_[--count_]);
                allocator.release(allocator.context, region);
                region = {};
            }
            pieces_ = {};
            arena_ = {};
            used_ = 0;
            split_ = false;
            return;
        }
        const auto requests = Requests(split_);
        for (std::size_t i = requests.size(); i; --i) {
            auto &region = arena_.*requests[i - 1].member;
            if (region.bytes) allocator.release(allocator.context, region);
            region = {};
        }
        arena_.stack = {};
        used_ = 0;
        split_ = false;
        arena_.dictionary_capacity = ImageOffset;
    }
    Arena View() const { return arena_; }
    std::uint32_t Used() const { return used_; }
    std::uint32_t Peak() const { return peak_; }
    unsigned Blocks() const { return used_ ? (arena_.pieces ? unsigned(DictionaryCount + 4) : split_ ? 5u : 4u) : 0u; }
  private:
    enum class Allocation { Ok, NoSpace, Invalid };
    // 分離配置は辞書の容量だけが異なる。割当順・解放順は共通。
    static std::span<const RegionRequest> Requests(bool split) {
        if (split) return SplitRequests;
        return RegionRequests;
    }
    Region &ScatteredRegion(unsigned index) {
        if (index < DictionaryCount) return pieces_.region[index];
        return arena_.*SplitRequests[index - DictionaryCount + 1].member;
    }
    static bool ValidRegion(Region region, std::uint32_t bytes, std::uint32_t alignment) {
        return region.address && !(region.address & (alignment - 1)) &&
            !(reinterpret_cast<std::uintptr_t>(region.bytes) & (alignment - 1)) &&
            region.address <= UINT32_MAX - bytes;
    }
    Allocation AcquireLayout(const Allocator &allocator, bool split, std::uint32_t dictionary_bytes) {
        split_ = split;
        arena_.dictionary_capacity = dictionary_bytes;
        for (const auto &request : Requests(split)) {
            auto &region = arena_.*request.member;
            const auto bytes = request.member == &Arena::dictionary ? dictionary_bytes : request.bytes;
            region = allocator.allocate(allocator.context, bytes, request.alignment);
            if (!region.bytes) { Release(allocator); return Allocation::NoSpace; }
            used_ += bytes;
            if (used_ > peak_) peak_ = used_;
            if (!ValidRegion(region, bytes, request.alignment)) { Release(allocator); return Allocation::Invalid; }
        }
        // 通常配置は細かい空き（CTRPFの予約跡など）を分断しない。失敗した時だけ独立したスタックを使う。
        if (!split) arena_.stack = {arena_.context.bytes + ContextBytes, arena_.context.address + ContextBytes};
        return Allocation::Ok;
    }
    Arena arena_{};
    DictionaryPieces pieces_{};
    std::array<std::uint8_t, DictionaryCount + 4> order_{};
    unsigned count_ = 0;
    bool exhausted_ = false;
    std::uint32_t used_ = 0, peak_ = 0;
    bool split_ = false;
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
// 6本の位置とサイズを確かめる。原資料全部のCRCは転送と同時に確認する。
bool InspectDictionaries(const romfs::Reader &, DictionaryLayout &);
bool LoadScatteredDictionaries(Arena, const romfs::Reader &, std::uint32_t crc);
// 辞書と圧縮されたコードを読み込んだ領域を、変換を呼べる状態にする。1 回だけ。
Failure Prepare(Arena arena, const Expected &expected, const Machine &machine, Usage *usage = nullptr);
// 用意の済んだ領域で変換し、候補を Results に並べる。
Failure Convert(Arena arena, std::span<const char16_t> reading, const Machine &machine, Usage *usage = nullptr);
const Output &Results(Arena arena);
} // namespace gohan::game::kanji
