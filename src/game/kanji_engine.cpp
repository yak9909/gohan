#include "game/kanji_engine.hpp"
#include "core/crc32.hpp"
#include "game/romfs.hpp"
#include <algorithm>
#include <array>
#include <cstring>

namespace gohan::game::kanji {
namespace {
constexpr std::uint32_t OriginalBase = 0x100000;
// 変換のコードの入口（元の番地）。
constexpr std::uint32_t InitializeContext = 0x190408, InitializeLanguage = 0x18C628;
constexpr std::uint32_t ConvertReading = 0x111FD4, ReadCandidate = 0x1181D0;
constexpr std::uint32_t RuleCallbacks[] = {0x19BECC, 0x19C334, 0x16B890};
constexpr std::uint32_t JapaneseLanguage = 1;
constexpr std::uint8_t StackFill = 0xA7;
constexpr std::uint32_t StackGuardBytes = 0x1000;
constexpr std::uint32_t HandleBytes = DictionaryHandleBytes, WorkBytes = DictionaryWorkBytes;
// 元の6ファイルは辞書内の非重複範囲。4B前置+3Bまでの整列と最終整列、
// 最大6個の見出し、3個の作業欄を全部加えた上限を保持する。
static_assert(LeanDictionaryBytes >= DictionaryBytes + 6 * 7 + 3 + 6 * HandleBytes + 3 * WorkBytes);
constexpr std::uint32_t FullDictionary = 0x50000;
// 文脈の中の、辞書の表の位置と、日本語の辞書を使う旗。
constexpr std::uint32_t DictionarySet = 236, DictionaryEntry = 36, RuleDictionaries = 720, ReadyFlag = 2476;

struct File {
    std::uint32_t offset = 0, bytes = 0, target = 0, handle = 0, work = 0;
    std::uint8_t kind = 0;
};
using Files = std::array<File, DictionaryCount>;
constexpr const char *FileNames[] = {"JA_small/njcon.a", "JA_small/32/njexyomi.a", "JA_small/32/njfzk.a",
                                     "JA_small/32/njtan.a", "JA_small/32/njubase1.a", "JA_small/32/njubase2.a"};

std::uint32_t Little(const std::uint8_t *p) {
    return p[0] | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24;
}
std::uint32_t Big(const std::uint8_t *p) {
    return std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 | std::uint32_t(p[2]) << 8 | p[3];
}
void Put(std::uint8_t *p, std::uint32_t value) { std::memcpy(p, &value, sizeof(value)); }
bool Fits(std::uint32_t offset, std::uint32_t bytes, std::uint32_t capacity) {
    return offset <= capacity && bytes <= capacity - offset;
}
Output &MutableResults(Arena arena) { return *reinterpret_cast<Output *>(arena.output.bytes); }

constexpr std::uint32_t Pointers[] = {0x30, 0x34, 0x44, 0x64, 0x3C, 0x2C, 0x28};
bool CheckDictionary(const std::uint8_t *head, File &file) {
    if (file.bytes < 0x68 || std::memcmp(head, "NJDC", 4) || std::memcmp(head + file.bytes - 4, "NJDC", 4)) return false;
    file.kind = Big(head + 8) == FullDictionary ? 3 : 0;
    if (file.kind)
        for (const auto pointer : Pointers)
            if (Big(head + pointer) >= file.bytes) return false;
    return true;
}
void MakeHandle(File &file, const std::uint8_t *head, std::uint32_t address, std::uint8_t *handle,
                std::uint32_t handleAddress) {
    if (!file.kind) { file.handle = address; return; }
    file.handle = handleAddress;
    std::memset(handle, 0, HandleBytes);
    Put(handle, Big(head + 8));
    Put(handle + 4, file.bytes);
    Put(handle + 8, 7);
    Put(handle + 16, address);
    constexpr std::uint32_t Slots[] = {20, 24, 32, 40, 44, 48, 56};
    for (unsigned i = 0; i < 7; ++i) Put(handle + Slots[i], address + Big(head + Pointers[i]));
    Put(handle + 28, Big(head + 0x38) ? address - 4 : 0);
    Put(handle + 36, address - 4);
    Put(handle + 52, address - 4);
}

// 別領域へ直接読んだ辞書。どのファイルもその内部に相対番地を収め、前置と見出しを同じ塊に作る。
bool PackScattered(Arena arena, Files &files, std::uint32_t &used) {
    const auto &parts = *arena.pieces;
    if (!parts.verified || !ValidDictionaryLayout(parts.layout)) return false;
    for (unsigned i = 0; i < files.size(); ++i) {
        const auto region = parts.region[i];
        auto &file = files[i];
        file.bytes = parts.layout[i].bytes;
        if (!region.bytes || !region.address || region.address > UINT32_MAX - PieceBytes(i, file.bytes) ||
            !CheckDictionary(region.bytes + 4, file)) return false;
    }
    used = 0;
    for (unsigned i = 0; i < files.size(); ++i) {
        const auto region = parts.region[i];
        auto &file = files[i];
        std::uint32_t at = (file.bytes + 7u) & ~3u; // 前置4Bと整列
        std::memset(region.bytes, 0, 4);
        MakeHandle(file, region.bytes + 4, region.address + 4, region.bytes + at, region.address + at);
        if (file.kind) at += HandleBytes;
        if (DictionaryNeedsWork(i)) {
            file.work = region.address + at;
            std::memset(region.bytes + at, 0, WorkBytes);
            at += WorkBytes;
        }
        used += at;
    }
    return true;
}

// 辞書の資源の中の 6 本を、領域の先頭へ詰める。確かめは全部、最初の書き込みより前に済ませる。
bool PackDictionaries(Arena arena, Files &files, std::uint32_t &used) {
    romfs::Index index;
    const auto read = [](void *context, std::uint64_t offset, void *out, std::size_t bytes) {
        std::memcpy(out, static_cast<const std::uint8_t *>(context) + offset, bytes);
        return true;
    };
    if (index.Open({arena.dictionary.bytes, DictionaryBytes, read}) != romfs::Failure::None) return false;
    std::array<File *, 6> order;
    for (std::size_t i = 0; i < files.size(); ++i) {
        romfs::Region region;
        if (index.Find(FileNames[i], region) != romfs::Failure::None) return false;
        files[i].offset = static_cast<std::uint32_t>(region.offset);
        files[i].bytes = static_cast<std::uint32_t>(region.size);
        order[i] = &files[i];
    }
    std::sort(order.begin(), order.end(), [](const File *a, const File *b) { return a->offset < b->offset; });
    used = 0;
    std::uint32_t sourceEnd = 0;
    for (File *file : order) {
        const auto *head = arena.dictionary.bytes + file->offset;
        if (!CheckDictionary(head, *file)) return false;
        if (file->offset < sourceEnd) return false;
        sourceEnd = file->offset + file->bytes;
        file->target = (used + 3u) & ~3u; // 前に 4 B のゼロを置く
        if (file->target + 4 > file->offset || !Fits(file->target, 4 + file->bytes, arena.dictionary_capacity)) return false;
        used = file->target + 4 + file->bytes;
    }
    if (!Fits((used + 3u) & ~3u, 6 * HandleBytes + 3 * WorkBytes, arena.dictionary_capacity)) return false;
    for (File *file : order) {
        std::memmove(arena.dictionary.bytes + file->target + 4, arena.dictionary.bytes + file->offset, file->bytes);
        std::memset(arena.dictionary.bytes + file->target, 0, 4);
    }
    used = (used + 3u) & ~3u;
    for (File &file : files) {
        const auto *head = arena.dictionary.bytes + file.target + 4;
        const auto address = arena.dictionary.address + file.target + 4;
        if (!file.kind) { file.handle = address; continue; }
        // エンジンが辞書を開いた時に作る見出しと同じ物。
        MakeHandle(file, head, address, arena.dictionary.bytes + used, arena.dictionary.address + used);
        used += HandleBytes;
    }
    return true;
}

void BindDictionaries(Arena arena, const Files &files, std::uint32_t &used) {
    auto *context = arena.context.bytes, *set = context + DictionarySet;
    constexpr std::uint8_t Order[] = {4, 5, 2, 3, 1};
    constexpr std::uint16_t Frequencies[8][6] = {
        {400, 550, 100, 560, 400, 500}, {400, 550, 100, 560, 400, 500}, {400, 500, 10, 0, 400, 500}, {0, 10, 10, 0, 0, 10},
        {10, 0, 100, 244, 10, 0},       {0, 0, 10, 0, 10, 0},           {10, 0, 950, 1000, 10, 0},   {0, 0, 10, 0, 10, 0}};
    for (unsigned i = 0; i < 8; ++i) {
        auto *entry = set + (i + 2) * DictionaryEntry;
        std::memset(entry, 0, DictionaryEntry);
        std::memcpy(entry + 20, Frequencies[i], sizeof(Frequencies[i]));
        if (i >= 5) {
            entry[0] = 1;
            Put(entry + 4, arena.image.address + RuleCallbacks[i - 5] - OriginalBase);
            continue;
        }
        const auto &file = files[Order[i]];
        entry[0] = file.kind;
        Put(entry + 4, file.handle);
        if (DictionaryNeedsWork(Order[i])) {
            if (arena.pieces) Put(entry + 32, file.work);
            else {
                std::memset(arena.dictionary.bytes + used, 0, WorkBytes);
                Put(entry + 32, arena.dictionary.address + used);
                used += WorkBytes;
            }
        }
    }
    for (unsigned i = 0; i < 3; ++i) Put(set + RuleDictionaries + i * 4, files[0].handle);
    context[ReadyFlag] = 1;
}

std::int32_t Call(Arena arena, const Machine &machine, std::uint32_t entry, const std::array<std::uint32_t, 6> &arguments) {
    return machine.call(arena.image.address + entry - OriginalBase, arena.stack.address + StackBytes, arguments.data());
}
// エンジンのスタックが末尾まで届いていたら、隣の文脈を壊したかもしれない。ほかの失敗より先に見る。
Failure Checked(Arena arena, Failure failure, Usage *usage) {
    const auto *stack = arena.stack.bytes;
    // 先頭の未変更領域から、スタックが使った範囲の下限を測る（同じ値を書いた欄は検出できない）。
    const auto *first = std::find_if(stack, stack + (usage ? StackBytes : StackGuardBytes), [](std::uint8_t byte) { return byte != StackFill; });
    if (usage) usage->stack_peak_bytes = std::max(usage->stack_peak_bytes, static_cast<std::uint32_t>(stack + StackBytes - first));
    return first >= stack + StackGuardBytes ? failure : Failure::Stack;
}
} // namespace

std::uint32_t Crc32(std::span<const std::uint8_t> bytes) { return core::Crc32(bytes); }

bool InspectDictionaries(const romfs::Reader &reader, DictionaryLayout &layout) {
    layout = {};
    romfs::Index index;
    if (reader.size != DictionaryBytes || index.Open(reader) != romfs::Failure::None) return false;
    DictionaryLayout candidate{};
    for (unsigned i = 0; i < candidate.size(); ++i) {
        romfs::Region data;
        if (index.Find(FileNames[i], data) != romfs::Failure::None ||
            data.offset > DictionaryBytes || data.size > DictionaryBytes - data.offset) return false;
        candidate[i] = {static_cast<std::uint32_t>(data.offset), static_cast<std::uint32_t>(data.size)};
    }
    if (!ValidDictionaryLayout(candidate)) return false;
    layout = candidate;
    return true;
}

bool LoadScatteredDictionaries(Arena arena, const romfs::Reader &reader, std::uint32_t expectedCrc) {
    if (!arena.pieces) return false;
    auto &parts = *arena.pieces;
    parts.verified = false;
    if (!arena.context.bytes || reader.size != DictionaryBytes) return false;
    if (!ValidDictionaryLayout(parts.layout)) return false;
    for (const auto &region : parts.region)
        if (!region.bytes) return false;
    // 16要素の表で既存CRC32を逐次計算。文脈領域の一時窓だけを使い、新たな常駐バッファは要らない。
    constexpr auto table = [] {
        std::array<std::uint32_t, 16> t{};
        for (unsigned i = 0; i < t.size(); ++i) {
            auto value = static_cast<std::uint32_t>(i);
            for (unsigned j = 0; j < 4; ++j) value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
            t[i] = value;
        }
        return t;
    }();
    constexpr std::uint32_t Window = 0x4000;
    static_assert(Window <= ContextBytes);
    auto *scratch = arena.context.bytes;
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::uint32_t at = 0; at < DictionaryBytes;) {
        const auto bytes = std::min(Window, DictionaryBytes - at);
        if (!reader.Read(at, scratch, bytes)) return false;
        for (std::uint32_t i = 0; i < bytes; ++i) {
            crc ^= scratch[i];
            crc = (crc >> 4) ^ table[crc & 15];
            crc = (crc >> 4) ^ table[crc & 15];
        }
        for (unsigned i = 0; i < DictionaryCount; ++i) {
            const auto file = parts.layout[i];
            const auto begin = std::max(at, file.offset);
            const auto end = std::min(at + bytes, file.offset + file.bytes);
            if (begin < end)
                std::memcpy(parts.region[i].bytes + 4 + begin - file.offset, scratch + begin - at, end - begin);
        }
        at += bytes;
    }
    // 読取専用ハンドルの表も再照合してから、コードの準備へ渡す。
    DictionaryLayout current{};
    parts.verified = ~crc == expectedCrc && InspectDictionaries(reader, current) && current == parts.layout;
    return parts.verified;
}

bool Unpack(std::span<const std::uint8_t> source, std::span<std::uint8_t> output) {
    if (source.size() < 8 || source.size() > output.size()) return false;
    const auto size = static_cast<std::uint32_t>(source.size()), end = static_cast<std::uint32_t>(output.size());
    const auto footer = Little(&source[size - 8]), extra = Little(&source[size - 4]);
    const auto packed = footer & 0xFFFFFF, skip = footer >> 24;
    if (skip < 8 || skip > packed || packed > size || extra != end - size) return false;
    const auto bottom = size - packed; // ここより前は圧縮されていない
    std::memcpy(output.data(), source.data(), bottom);
    std::uint32_t in = size - skip, out = end;
    while (in > bottom) {
        const auto flags = source[--in];
        for (unsigned mask = 0x80; mask && in > bottom; mask >>= 1) {
            if (!(flags & mask)) {
                if (out <= bottom) return false;
                output[--out] = source[--in];
                continue;
            }
            if (in - bottom < 2) return false;
            in -= 2;
            const auto token = source[in] | std::uint32_t(source[in + 1]) << 8;
            const auto count = (token >> 12) + 3, distance = (token & 0xFFF) + 2;
            if (count > out - bottom || distance >= end - out) return false;
            for (std::uint32_t i = 0; i < count; ++i) { output[out - 1] = output[out + distance]; --out; }
        }
    }
    return out == bottom;
}

Failure Prepare(Arena arena, const Expected &expected, const Machine &machine, Usage *usage) {
    if (!arena.pieces && (arena.dictionary_capacity < DictionaryBytes || arena.dictionary_capacity > ImageOffset)) return Failure::Layout;
    if (expected.source_bytes > SourceCapacity || expected.code_bytes > ImageBytes) return Failure::Unpack;
    auto *image = arena.image.bytes;
    std::memset(image, 0, ImageBytes);
    if (!Unpack({arena.context.bytes, expected.source_bytes}, {image, expected.code_bytes})) return Failure::Unpack;
    if (Crc32({image, expected.code_bytes}) != expected.code_crc) return Failure::Identity;
    Files files;
    std::uint32_t used = 0;
    if (!(arena.pieces ? PackScattered(arena, files, used) : PackDictionaries(arena, files, used))) return Failure::Layout;
    for (const auto &item : expected.relocations)
        if (item.site < OriginalBase || !Fits(item.site - OriginalBase, 4, expected.code_bytes) ||
            Little(image + item.site - OriginalBase) != item.value ||
            item.value < OriginalBase || item.value >= OriginalBase + ImageBytes) return Failure::Relocation;
    const auto delta = arena.image.address - OriginalBase;
    for (const auto &item : expected.relocations) Put(image + item.site - OriginalBase, item.value + delta);
    std::memset(arena.context.bytes, 0, ContextBytes);
    std::memset(arena.stack.bytes, StackFill, StackBytes);
    machine.sync();
    const auto context = arena.context.address;
    Call(arena, machine, InitializeContext, {context});
    BindDictionaries(arena, files, used);
    if (usage) usage->dictionary_bytes = used;
    const bool ready = Call(arena, machine, InitializeLanguage, {context, JapaneseLanguage}) >= 0;
    return Checked(arena, ready ? Failure::None : Failure::Initialize, usage);
}

Failure Convert(Arena arena, std::span<const char16_t> reading, const Machine &machine, Usage *usage) {
    auto &output = MutableResults(arena);
    output.count = 0;
    output.complete = false;
    if (reading.empty() || reading.size() >= TextUnits || std::find(reading.begin(), reading.end(), u'\0') != reading.end())
        return Failure::Input;
    std::fill(std::begin(output.input), std::end(output.input), u'\0');
    std::copy(reading.begin(), reading.end(), output.input);
    std::memset(arena.stack.bytes, StackFill, StackBytes);
    const auto context = arena.context.address, results = arena.output.address;
    constexpr std::uint32_t Longest = TextUnits - 1, TextBytes = TextUnits * sizeof(char16_t);
    if (Call(arena, machine, ConvertReading,
             {context, 0, results + std::uint32_t(offsetof(Output, input)), 0, 0, Longest}) < 0) return Checked(arena, Failure::Convert, usage);
    std::uint32_t count = 0;
    for (; count < MaxCandidates; ++count) {
        const auto length = Call(arena, machine, ReadCandidate,
                                 {context, results + std::uint32_t(offsetof(Output, text)) + count * TextBytes, 0, count, TextBytes, 0});
        if (length < 0 || length > std::int32_t(Longest)) return Checked(arena, Failure::Convert, usage);
        if (!length) { output.complete = true; break; }
        output.lengths[count] = static_cast<std::uint16_t>(length);
        output.text[count][length] = u'\0';
    }
    const auto failure = Checked(arena, Failure::None, usage);
    if (failure == Failure::None) output.count = count;
    return failure;
}

const Output &Results(Arena arena) { return MutableResults(arena); }
} // namespace gohan::game::kanji
