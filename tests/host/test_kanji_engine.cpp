#include "game/kanji_relocations.hpp"
#include "kanji_fixture.hpp"
#include <cassert>
#include <functional>

namespace {
using namespace gohan::game::kanji;
using kanji_fixture::Bytes;
constexpr std::uint32_t Address = 0x08001000, Base = 0x100000;
constexpr Relocation Table[] = {{Base + 0x10, Base + 0x200}, {Base + 0x20, Base + ImageBytes - 4}, {Base + 0x3FF8, Base}};

std::uint32_t Word(const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
struct Rig {
    Bytes memory = Bytes(ArenaBytes);
    Bytes code = Bytes(0x4000);
    kanji_fixture::Dictionary dictionary = kanji_fixture::MakeDictionary(DictionaryBytes);
    std::uint32_t sourceBytes = 0;
    int candidates = 3, synced = 0;
    std::int32_t languageResult = 0, convertResult = 0, badLength = 0;
    bool overflow = false;
    std::vector<std::uint32_t> calls;
    std::uint32_t boundHandles[8]{}, boundWork[8]{};
    Rig() {
        for (std::size_t i = 0; i < code.size(); ++i) code[i] = std::uint8_t(i / 5 * 13 + i / 700);
        for (const auto &item : Table) kanji_fixture::Put(code, item.site - Base, item.value);
        Fill();
    }
    void Fill() {
        const auto packed = kanji_fixture::Pack(code, 0x120);
        assert(packed.size() < code.size());
        sourceBytes = std::uint32_t(packed.size());
        std::copy(dictionary.bytes.begin(), dictionary.bytes.end(), memory.begin());
        std::copy(packed.begin(), packed.end(), memory.begin() + SourceOffset);
    }
    Arena View() { return {memory.data(), Address}; }
    Expected Want() const { return {sourceBytes, std::uint32_t(code.size()), Crc32(code), Table}; }
};
Rig *rig;
std::int32_t Call(std::uint32_t entry, std::uint32_t top, const std::uint32_t *a) {
    auto &r = *rig;
    const auto original = entry - Address - ImageOffset + Base;
    r.calls.push_back(original);
    assert(top == Address + StackOffset + StackBytes && a[0] == Address + ContextOffset);
    if (r.overflow) r.memory[StackOffset + 5] = 0;
    switch (original) {
    case 0x190408: assert(r.synced == 1); return 0;
    case 0x18C628:
        assert(a[1] == 1);
        for (unsigned i = 0; i < 8; ++i) {
            const auto *e = &r.memory[ContextOffset + 236 + (i + 2) * 36];
            r.boundHandles[i] = Word(e + 4); r.boundWork[i] = Word(e + 32);
        }
        assert(r.memory[ContextOffset + 2476] == 1);
        return r.languageResult;
    case 0x111FD4: {
        assert(a[1] == 0 && a[3] == 0 && a[4] == 0 && a[5] == 55);
        assert(!std::memcmp(&r.memory[a[2] - Address], u"かな", 6));
        return r.convertResult;
    }
    case 0x1181D0: {
        assert(a[2] == 0 && a[4] == 112 && a[5] == 0);
        if (int(a[3]) >= r.candidates) return 0;
        if (r.badLength) return r.badLength;
        const char16_t text[] = {char16_t(0x4E00 + a[3]), u'字'};
        std::memcpy(&r.memory[a[1] - Address], text, sizeof(text));
        return 2;
    }
    }
    assert(false); return -1;
}
void Sync() { ++rig->synced; }
constexpr Machine Fake{Call, Sync};

void PrepareAndConvert() {
    Rig r; rig = &r;
    assert(Prepare(r.View(), r.Want(), Fake) == Failure::None);
    // 置き直した語だけがずれ、ほかは元のまま。
    const auto *image = &r.memory[ImageOffset];
    auto expected = r.code;
    for (const auto &item : Table) kanji_fixture::Put(expected, item.site - Base, item.value + Address + ImageOffset - Base);
    assert(!std::memcmp(image, expected.data(), expected.size()));
    // 辞書は元の中身のまま、4 B のゼロの後ろに詰まっている。見出しの要る辞書は中の番地を持つ。
    const unsigned order[] = {4, 5, 2, 3, 1};
    for (unsigned i = 0; i < 5; ++i) {
        const auto file = order[i];
        auto data = r.boundHandles[i] - Address;
        if (file != 2 && file != 3) {
            const auto *handle = &r.memory[data];
            assert(Word(handle) == 0x50000 && Word(handle + 4) == r.dictionary.sizes[file] && Word(handle + 8) == 7);
            data = Word(handle + 16) - Address;
            assert(Word(handle + 20) == Address + data + 0x80 + file && Word(handle + 56) == Address + data + 0x80 + 6 * 16 + file);
            assert(Word(handle + 28) == (file == 4 ? Address + data - 4 : 0) && Word(handle + 36) == Address + data - 4);
        }
        assert(!Word(&r.memory[data - 4]));
        assert(!std::memcmp(&r.memory[data], &r.dictionary.bytes[r.dictionary.offsets[file]], r.dictionary.sizes[file]));
        assert((r.boundWork[i] != 0) == (i == 0 || i == 1 || i == 4));
    }
    for (unsigned i = 5; i < 8; ++i) assert(r.boundHandles[i] > Address + ImageOffset && r.boundHandles[i] < Address + ContextOffset);

    for (int round = 0; round < 2; ++round) { // 用意は 1 回で、続けて変換できる
        assert(Convert(r.View(), std::u16string_view(u"かな"), Fake) == Failure::None);
        const auto &out = Results(r.View());
        assert(out.count == 3 && out.complete && out.lengths[2] == 2 && out.text[2][0] == 0x4E02 && !out.text[2][2]);
    }
    r.candidates = 1000;
    assert(Convert(r.View(), std::u16string_view(u"かな"), Fake) == Failure::None);
    assert(Results(r.View()).count == MaxCandidates && !Results(r.View()).complete);
    r.candidates = 0;
    assert(Convert(r.View(), std::u16string_view(u"かな"), Fake) == Failure::None && Results(r.View()).count == 0);

    const auto fails = [&](Failure want) {
        assert(Convert(r.View(), std::u16string_view(u"かな"), Fake) == want && Results(r.View()).count == 0);
    };
    r.candidates = 3; r.convertResult = -1; fails(Failure::Convert); r.convertResult = 0;
    for (const int length : {-1, 56}) { r.badLength = length; fails(Failure::Convert); }
    r.badLength = 0; r.overflow = true; fails(Failure::Stack);
    // 溢れは、ほかの失敗と重なっても溢れとして返す（領域を捨てて用意からやり直すため）。
    r.convertResult = -1; fails(Failure::Stack); r.convertResult = 0;
    r.badLength = 56; fails(Failure::Stack); r.badLength = 0; r.overflow = false;
    const auto before = r.calls.size();
    const char16_t zero[] = {u'あ', u'\0', u'い'}, longest[TextUnits] = {};
    assert(Convert(r.View(), {}, Fake) == Failure::Input);
    assert(Convert(r.View(), zero, Fake) == Failure::Input);
    assert(Convert(r.View(), longest, Fake) == Failure::Input);
    assert(r.calls.size() == before);
}
void Rejects(Failure want, const std::function<void(Rig &)> &change, bool called = false) {
    Rig r; rig = &r;
    change(r);
    assert(Prepare(r.View(), r.Want(), Fake) == want);
    assert(r.calls.empty() == !called);
}
void RejectedInput() {
    using kanji_fixture::PutBig;
    const auto file = [](Rig &r, unsigned i, unsigned at) -> std::uint8_t & { return r.memory[r.dictionary.offsets[i] + at]; };
    Rejects(Failure::Initialize, [](Rig &r) { r.languageResult = -1; }, true);
    Rejects(Failure::Stack, [](Rig &r) { r.overflow = true; }, true);
    Rejects(Failure::Stack, [](Rig &r) { r.overflow = true; r.languageResult = -1; }, true);
    Rejects(Failure::Layout, [](Rig &r) { r.memory[0] = 41; });
    Rejects(Failure::Layout, [&](Rig &r) { file(r, 3, 0) = 'X'; });
    Rejects(Failure::Layout, [&](Rig &r) { file(r, 2, r.dictionary.sizes[2] - 1) = 'X'; });
    Rejects(Failure::Layout, [](Rig &r) { PutBig(r.memory, r.dictionary.offsets[4] + 0x64, r.dictionary.sizes[4]); });
    // 1 件でも値が違えば、1 語も書かない。
    Rig r; rig = &r;
    kanji_fixture::Put(r.code, Table[2].site - Base, Base + 4); r.Fill();
    auto want = r.Want();
    assert(Prepare(r.View(), want, Fake) == Failure::Relocation && r.calls.empty());
    assert(!std::memcmp(&r.memory[ImageOffset], r.code.data(), r.code.size()));
    r.Fill();
    want.code_crc ^= 1;
    assert(Prepare(r.View(), want, Fake) == Failure::Identity && r.calls.empty());
    const Relocation outside[] = {{Base + std::uint32_t(r.code.size()) - 3, Base}}, before[] = {{Base - 4, Base}};
    for (const auto &bad : {std::span<const Relocation>(outside), std::span<const Relocation>(before)}) {
        Rig again; rig = &again;
        want = again.Want(); want.relocations = bad;
        assert(Prepare(again.View(), want, Fake) == Failure::Relocation);
    }
}
void UnpackEdges() {
    Bytes data(3000);
    for (std::size_t i = 0; i < data.size(); ++i) data[i] = std::uint8_t(i % 11 * (i / 400));
    for (const std::size_t raw : {0u, 1u, 777u}) {
        const auto packed = kanji_fixture::Pack(data, raw);
        Bytes out(data.size());
        assert(Unpack(packed, out) && out == data);
        Bytes shorter(data.size() - 1);
        assert(!Unpack(packed, shorter));
        // どこで切れても、壊れても、範囲の外を触らず戻る（中身の正しさは CRC が見る）。
        for (std::size_t n = 0; n < packed.size(); n += 7) assert(!Unpack({packed.data(), n}, out));
        for (std::size_t n = 0; n < packed.size(); ++n) { auto broken = packed; broken[n] ^= 0xFF; (void)Unpack(broken, out); }
    }
    assert(!Unpack({}, data));
}
void RealTable() {
    static_assert(std::size(Relocations) == 315);
    std::uint32_t last = 0;
    for (const auto &item : Relocations) {
        assert(item.site > last && item.site + 4 <= Base + CodeBytes && item.value >= Base && item.value < Base + ImageBytes);
        last = item.site + 3;
    }
    const std::uint8_t digits[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    assert(Crc32(digits) == 0xCBF43926);
}
}
int main() { PrepareAndConvert(); RejectedInput(); UnpackEdges(); RealTable(); }
