#include "game/kanji_engine.hpp"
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
constexpr std::uint32_t HandleBytes = 64, WorkBytes = 6236;
constexpr std::uint32_t FullDictionary = 0x50000;
// 文脈の中の、辞書の表の位置と、日本語の辞書を使う旗。
constexpr std::uint32_t DictionarySet = 236, DictionaryEntry = 36, RuleDictionaries = 720, ReadyFlag = 2476;

struct File {
    std::uint32_t offset = 0, bytes = 0, target = 0, handle = 0;
    std::uint8_t kind = 0;
};
using Files = std::array<File, 6>;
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
Output &MutableResults(Arena arena) { return *reinterpret_cast<Output *>(arena.bytes + OutputOffset); }

// 辞書の資源の中の 6 本を、領域の先頭へ詰める。確かめは全部、最初の書き込みより前に済ませる。
bool PackDictionaries(Arena arena, Files &files, std::uint32_t &used) {
    romfs::Index index;
    const auto read = [](void *context, std::uint64_t offset, void *out, std::size_t bytes) {
        std::memcpy(out, static_cast<const std::uint8_t *>(context) + offset, bytes);
        return true;
    };
    if (index.Open({arena.bytes, DictionaryBytes, read}) != romfs::Failure::None) return false;
    std::array<File *, 6> order;
    for (std::size_t i = 0; i < files.size(); ++i) {
        romfs::Region region;
        if (index.Find(FileNames[i], region) != romfs::Failure::None) return false;
        files[i].offset = static_cast<std::uint32_t>(region.offset);
        files[i].bytes = static_cast<std::uint32_t>(region.size);
        order[i] = &files[i];
    }
    std::sort(order.begin(), order.end(), [](const File *a, const File *b) { return a->offset < b->offset; });
    constexpr std::uint32_t Pointers[] = {0x30, 0x34, 0x44, 0x64, 0x3C, 0x2C, 0x28};
    used = 0;
    std::uint32_t sourceEnd = 0;
    for (File *file : order) {
        const auto *head = arena.bytes + file->offset;
        if (file->bytes < 0x68 || std::memcmp(head, "NJDC", 4) || std::memcmp(head + file->bytes - 4, "NJDC", 4)) return false;
        if (file->offset < sourceEnd) return false;
        sourceEnd = file->offset + file->bytes;
        file->target = (used + 3u) & ~3u; // 前に 4 B のゼロを置く
        if (file->target + 4 > file->offset || !Fits(file->target, 4 + file->bytes, ImageOffset)) return false;
        used = file->target + 4 + file->bytes;
        file->kind = Big(head + 8) == FullDictionary ? 3 : 0;
        if (file->kind)
            for (const auto pointer : Pointers)
                if (Big(head + pointer) >= file->bytes) return false;
    }
    if (!Fits((used + 3u) & ~3u, 6 * HandleBytes + 3 * WorkBytes, ImageOffset)) return false;
    for (File *file : order) {
        std::memmove(arena.bytes + file->target + 4, arena.bytes + file->offset, file->bytes);
        std::memset(arena.bytes + file->target, 0, 4);
    }
    used = (used + 3u) & ~3u;
    for (File &file : files) {
        const auto *head = arena.bytes + file.target + 4;
        const auto address = arena.address + file.target + 4;
        if (!file.kind) { file.handle = address; continue; }
        // エンジンが辞書を開いた時に作る見出しと同じ物。
        auto *handle = arena.bytes + used;
        file.handle = arena.address + used;
        used += HandleBytes;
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
    return true;
}

void BindDictionaries(Arena arena, const Files &files, std::uint32_t &used) {
    auto *context = arena.bytes + ContextOffset, *set = context + DictionarySet;
    constexpr std::uint8_t Order[] = {4, 5, 2, 3, 1};
    constexpr bool NeedsWork[] = {true, true, false, false, true};
    constexpr std::uint16_t Frequencies[8][6] = {
        {400, 550, 100, 560, 400, 500}, {400, 550, 100, 560, 400, 500}, {400, 500, 10, 0, 400, 500}, {0, 10, 10, 0, 0, 10},
        {10, 0, 100, 244, 10, 0},       {0, 0, 10, 0, 10, 0},           {10, 0, 950, 1000, 10, 0},   {0, 0, 10, 0, 10, 0}};
    for (unsigned i = 0; i < 8; ++i) {
        auto *entry = set + (i + 2) * DictionaryEntry;
        std::memset(entry, 0, DictionaryEntry);
        std::memcpy(entry + 20, Frequencies[i], sizeof(Frequencies[i]));
        if (i >= 5) {
            entry[0] = 1;
            Put(entry + 4, arena.address + ImageOffset + RuleCallbacks[i - 5] - OriginalBase);
            continue;
        }
        const auto &file = files[Order[i]];
        entry[0] = file.kind;
        Put(entry + 4, file.handle);
        if (NeedsWork[i]) {
            std::memset(arena.bytes + used, 0, WorkBytes);
            Put(entry + 32, arena.address + used);
            used += WorkBytes;
        }
    }
    for (unsigned i = 0; i < 3; ++i) Put(set + RuleDictionaries + i * 4, files[0].handle);
    context[ReadyFlag] = 1;
}

std::int32_t Call(Arena arena, const Machine &machine, std::uint32_t entry, const std::array<std::uint32_t, 6> &arguments) {
    return machine.call(arena.address + ImageOffset + entry - OriginalBase, arena.address + StackOffset + StackBytes, arguments.data());
}
// エンジンのスタックが末尾まで届いていたら、隣の文脈を壊したかもしれない。ほかの失敗より先に見る。
Failure Checked(Arena arena, Failure failure) {
    const auto *stack = arena.bytes + StackOffset;
    const bool intact = std::all_of(stack, stack + StackGuardBytes, [](std::uint8_t byte) { return byte == StackFill; });
    return intact ? failure : Failure::Stack;
}
} // namespace

std::uint32_t Crc32(std::span<const std::uint8_t> bytes) {
    static constexpr auto Table = [] {
        std::array<std::uint32_t, 256> table{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            auto value = i;
            for (unsigned bit = 0; bit < 8; ++bit) value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
            table[i] = value;
        }
        return table;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const auto byte : bytes) crc = (crc >> 8) ^ Table[(crc ^ byte) & 0xFF];
    return ~crc;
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

Failure Prepare(Arena arena, const Expected &expected, const Machine &machine) {
    if (expected.source_bytes > SourceCapacity || expected.code_bytes > ImageBytes) return Failure::Unpack;
    auto *image = arena.bytes + ImageOffset;
    std::memset(image, 0, ImageBytes);
    if (!Unpack({arena.bytes + SourceOffset, expected.source_bytes}, {image, expected.code_bytes})) return Failure::Unpack;
    if (Crc32({image, expected.code_bytes}) != expected.code_crc) return Failure::Identity;
    Files files;
    std::uint32_t used = 0;
    if (!PackDictionaries(arena, files, used)) return Failure::Layout;
    for (const auto &item : expected.relocations)
        if (item.site < OriginalBase || !Fits(item.site - OriginalBase, 4, expected.code_bytes) ||
            Little(image + item.site - OriginalBase) != item.value ||
            item.value < OriginalBase || item.value >= OriginalBase + ImageBytes) return Failure::Relocation;
    const auto delta = arena.address + ImageOffset - OriginalBase;
    for (const auto &item : expected.relocations) Put(image + item.site - OriginalBase, item.value + delta);
    std::memset(arena.bytes + ContextOffset, 0, ContextBytes);
    std::memset(arena.bytes + StackOffset, StackFill, StackBytes);
    machine.sync();
    const auto context = arena.address + ContextOffset;
    Call(arena, machine, InitializeContext, {context});
    BindDictionaries(arena, files, used);
    const bool ready = Call(arena, machine, InitializeLanguage, {context, JapaneseLanguage}) >= 0;
    return Checked(arena, ready ? Failure::None : Failure::Initialize);
}

Failure Convert(Arena arena, std::span<const char16_t> reading, const Machine &machine) {
    auto &output = MutableResults(arena);
    output.count = 0;
    output.complete = false;
    if (reading.empty() || reading.size() >= TextUnits || std::find(reading.begin(), reading.end(), u'\0') != reading.end())
        return Failure::Input;
    std::fill(std::begin(output.input), std::end(output.input), u'\0');
    std::copy(reading.begin(), reading.end(), output.input);
    std::memset(arena.bytes + StackOffset, StackFill, StackBytes);
    const auto context = arena.address + ContextOffset, results = arena.address + OutputOffset;
    constexpr std::uint32_t Longest = TextUnits - 1, TextBytes = TextUnits * sizeof(char16_t);
    if (Call(arena, machine, ConvertReading,
             {context, 0, results + std::uint32_t(offsetof(Output, input)), 0, 0, Longest}) < 0) return Checked(arena, Failure::Convert);
    std::uint32_t count = 0;
    for (; count < MaxCandidates; ++count) {
        const auto length = Call(arena, machine, ReadCandidate,
                                 {context, results + std::uint32_t(offsetof(Output, text)) + count * TextBytes, 0, count, TextBytes, 0});
        if (length < 0 || length > std::int32_t(Longest)) return Checked(arena, Failure::Convert);
        if (!length) { output.complete = true; break; }
        output.lengths[count] = static_cast<std::uint16_t>(length);
        output.text[count][length] = u'\0';
    }
    const auto failure = Checked(arena, Failure::None);
    if (failure == Failure::None) output.count = count;
    return failure;
}

const Output &Results(Arena arena) { return MutableResults(arena); }
} // namespace gohan::game::kanji
