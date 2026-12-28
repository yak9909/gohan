#include "game/kanji_relocations.hpp"
#include "kanji_fixture.hpp"
#include "game/romfs.hpp"
#include <cassert>
#include <functional>
#include <algorithm>
#include <cstdlib>
#include <cstdio>

namespace {
using namespace gohan::game::kanji;
using kanji_fixture::Bytes;
constexpr std::uint32_t Address = 0x08001000, Base = 0x100000;
constexpr Relocation Table[] = {{Base + 0x10, Base + 0x200}, {Base + 0x20, Base + ImageBytes - 4}, {Base + 0x3FF8, Base}};

std::uint32_t Word(const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
struct Rig {
    Bytes memory = Bytes(ArenaBytes);
    Arena external;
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
        const auto arena = View();
        if (!arena.pieces) std::copy(dictionary.bytes.begin(), dictionary.bytes.end(), arena.dictionary.bytes);
        std::copy(packed.begin(), packed.end(), arena.context.bytes);
    }
    Arena View() { return external.dictionary.bytes || external.pieces ? external : Arena{memory.data(), Address}; }
    Expected Want() const { return {sourceBytes, std::uint32_t(code.size()), Crc32(code), Table}; }
};
Rig *rig;
std::int32_t Call(std::uint32_t entry, std::uint32_t top, const std::uint32_t *a) {
    auto &r = *rig;
    const auto arena = r.View();
    const auto original = entry - arena.image.address + Base;
    r.calls.push_back(original);
    assert(top == arena.stack.address + StackBytes && a[0] == arena.context.address);
    if (r.overflow) arena.stack.bytes[5] = 0;
    switch (original) {
    case 0x190408: assert(r.synced == 1); return 0;
    case 0x18C628:
        assert(a[1] == 1);
        for (unsigned i = 0; i < 8; ++i) {
            const auto *e = arena.context.bytes + 236 + (i + 2) * 36;
            r.boundHandles[i] = Word(e + 4); r.boundWork[i] = Word(e + 32);
        }
        assert(arena.context.bytes[2476] == 1);
        return r.languageResult;
    case 0x111FD4: {
        assert(a[1] == 0 && a[3] == 0 && a[4] == 0 && a[5] == 55);
        assert(!std::memcmp(arena.output.bytes + a[2] - arena.output.address, u"かな", 6));
        arena.stack.bytes[StackBytes - 256] = 0;
        return r.convertResult;
    }
    case 0x1181D0: {
        assert(a[2] == 0 && a[4] == 112 && a[5] == 0);
        if (int(a[3]) >= r.candidates) return 0;
        if (r.badLength) return r.badLength;
        const char16_t text[] = {char16_t(0x4E00 + a[3]), u'字'};
        std::memcpy(arena.output.bytes + a[1] - arena.output.address, text, sizeof(text));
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

struct ModelHeap {
    struct Hole { std::uint32_t begin, bytes; };
    struct Live { void *raw; Region region; Hole reserved; std::uint32_t bytes; };
    std::vector<Hole> holes;
    std::vector<Live> live;
    int failAt = -1, requests = 0;
    bool badAlignment = false;
    std::uint32_t maximumUsed = 0;
    explicit ModelHeap(bool idleCtrpf = false, unsigned tail_reduction = 0, bool actualAlignment = false) : holes{{0x02000000, 48648}, {0x03000000, 65160},
        {0x04000000, 21000}, {0x05000000, 4062480-tail_reduction}, {0x01000000, 786440}} {
        if (actualAlignment) {
            holes[0].begin = 0x06100000; holes[1].begin = 0x06200000; holes[2].begin = 0x06280000;
            holes[3].begin = 0x063ec2f0; holes[4].begin = 0x060bd2b8;
        }
        if (!idleCtrpf) holes.pop_back();
    }
    std::uint32_t Free() const {
        std::uint32_t total = 0; for (auto hole : holes) total += hole.bytes; return total;
    }
    std::uint32_t Largest() const {
        std::uint32_t largest = 0; for (auto hole : holes) largest = std::max(largest, hole.bytes); return largest;
    }
    Region Allocate(std::uint32_t bytes, std::uint32_t alignment) {
        if (requests++ == failAt) return {};
        // 管理費8バイトと8バイト境界、前後の整列を模す。実機newlibの配置そのものではない。
        const auto rounded = (bytes + 7u) & ~7u;
        std::size_t best = holes.size(); std::uint32_t start = 0;
        for (std::size_t i = 0; i < holes.size(); ++i) {
            const auto h = holes[i];
            const auto at = (h.begin + 8 + alignment - 1) & ~(alignment - 1);
            if (at + rounded > h.begin + h.bytes) continue;
            if (best == holes.size() || h.bytes < holes[best].bytes) { best = i; start = at; }
        }
        if (best == holes.size()) return {};
        const auto hole = holes[best];
        holes.erase(holes.begin() + best);
        if (hole.begin < start - 8) holes.push_back({hole.begin, start - 8 - hole.begin});
        const auto end = start + rounded;
        if (end < hole.begin + hole.bytes) holes.push_back({end, hole.begin + hole.bytes - end});
        auto *raw = std::malloc(bytes + alignment + 16); assert(raw);
        auto *aligned = reinterpret_cast<std::uint8_t *>((reinterpret_cast<std::uintptr_t>(raw) + alignment - 1) & ~(std::uintptr_t(alignment) - 1));
        Region region{aligned, start + (badAlignment ? 1u : 0u)};
        std::memset(aligned + bytes, 0xCD, 16);
        live.push_back({raw, region, {start - 8, rounded + 8}, bytes});
        std::uint32_t used = 0; for (const auto &l : live) used += l.reserved.bytes;
        maximumUsed = std::max(maximumUsed, used);
        return region;
    }
    void Release(Region region) {
        auto it = std::find_if(live.begin(), live.end(), [&](const Live &l) { return l.region.bytes == region.bytes; }); assert(it != live.end());
        assert(std::all_of(region.bytes + it->bytes, region.bytes + it->bytes + 16, [](auto b) { return b == 0xCD; }));
        std::free(it->raw); holes.push_back(it->reserved); live.erase(it);
        std::sort(holes.begin(), holes.end(), [](Hole a, Hole b) { return a.begin < b.begin; });
        for (std::size_t i = 1; i < holes.size();) {
            if (holes[i - 1].begin + holes[i - 1].bytes == holes[i].begin) {
                holes[i - 1].bytes += holes[i].bytes; holes.erase(holes.begin() + i);
            } else ++i;
        }
    }
    Allocator Api() { return {this,
        [](void *self, std::uint32_t bytes, std::uint32_t alignment) { return static_cast<ModelHeap *>(self)->Allocate(bytes, alignment); },
        [](void *self, Region region) { static_cast<ModelHeap *>(self)->Release(region); }}; }
};
void FragmentedStorage() {
    for (const bool idleCtrpf : {false, true}) {
        ModelHeap heap(idleCtrpf);
        const auto initial = heap.Free();
        assert(initial == 4197288 + (idleCtrpf ? 786440 : 0));
        // 同じ最大の塊では、従来の一括要求は管理費の前から不足する。
        assert(heap.Largest() == 4062480 && !heap.Allocate(ArenaBytes + 4095, 8).bytes);
        Storage storage;
        const auto api = heap.Api();
        for (int open = 0; open < 2; ++open) {
            assert(storage.Acquire(api) && !storage.Acquire(api));
            assert(storage.Used() == ResidentBytes && heap.live.size() == std::size(RegionRequests));
            const auto arena = storage.View();
            for (const auto &request : RegionRequests) {
                const auto region = arena.*request.member;
                assert(region.bytes && !(region.address & (request.alignment - 1)));
            }
            assert(arena.image.address != arena.dictionary.address + ImageOffset);
            assert(arena.stack.address == arena.context.address + ContextBytes);
            // 描画/名前/アイコンは模型の既存使用中チャンクのまま。CTRPFが空なら Search 用ブロックも取れる。
            Region search;
            if (idleCtrpf) { search = heap.Allocate(0xC0000, 8); assert(search.bytes); }
            Rig r; rig = &r; r.external = arena; r.Fill();
            Usage usage;
            assert(Prepare(arena, r.Want(), Fake, &usage) == Failure::None);
            assert(usage.dictionary_bytes > 0 && usage.dictionary_bytes <= ImageOffset);
            for (int retry = 0; retry < 2; ++retry) {
                r.candidates = retry ? 1000 : 3;
                assert(Convert(arena, std::u16string_view(u"かな"), Fake, &usage) == Failure::None);
                assert(usage.stack_peak_bytes == 256);
                assert(Results(arena).count == (retry ? MaxCandidates : 3));
                assert(Results(arena).complete == !retry);
                auto *e = arena.context.bytes + 236 + 2 * 36;
                const auto handle = Word(e + 4);
                assert(handle >= arena.dictionary.address && handle < arena.dictionary.address + ImageOffset);
                assert(Word(e + 32) >= arena.dictionary.address && Word(e + 32) < arena.dictionary.address + ImageOffset);
            }
            if (search.bytes) heap.Release(search);
            std::printf("%s: free %u -> %u, largest %u, resident %u, peak %u bytes\n", idleCtrpf ? "idle CTRPF" : "active CTRPF",
                        initial, heap.Free(), heap.Largest(), storage.Used(), heap.maximumUsed);
            storage.Release(api); storage.Release(api);
            assert(!storage.Used() && heap.live.empty() && heap.Free() == initial);
            // 切替でCTRPFの予約を改めて取り返せる。アイコン用の塊は返さない。
            if (idleCtrpf) { auto block = heap.Allocate(0xC0000, 8); assert(block.bytes); heap.Release(block); }
        }
    }
    for (std::size_t fail = 0; fail < std::size(RegionRequests); ++fail) {
        ModelHeap heap; Storage storage; const auto api = heap.Api(); heap.failAt = static_cast<int>(fail);
        assert(!storage.Acquire(api) && !storage.Used() && heap.live.empty() && heap.Free() == 4197288);
        heap.failAt = -1; assert(storage.Acquire(api)); storage.Release(api); assert(heap.Free() == 4197288);
    }
    ModelHeap heap; Storage storage; heap.badAlignment = true;
    assert(!storage.Acquire(heap.Api()) && heap.live.empty());
}

void CoexistFallback() {
    // 統合版の静的領域増加を保守的に48 KiB控除。従来の4領域失敗後、容量を変えず再配置する。
    for (bool idle : {false,true}) {
        ModelHeap heap(idle,48*1024); Storage storage; const auto initial=heap.Free(); const auto api=heap.Api();
        assert(!storage.Acquire(api) && heap.Free()==initial && heap.live.empty());
        for (unsigned i=0;i<2;++i) {
            const bool ok=storage.AcquireForInput(api);
            assert(ok); // 小さい控除の模型では予約使用中も第三配置で収まる。
            if(ok){
                assert(storage.Used()==(idle ? ResidentBytes : CompactResidentBytes) && storage.Blocks()==5 && heap.live.size()==5);
                const auto arena=storage.View();
                assert(arena.stack.address!=arena.context.address+ContextBytes);
                assert(!(arena.stack.address&15u));
                Rig r; r.external=arena; r.Fill(); rig=&r;
                Usage usage;
                assert(Prepare(arena,r.Want(),Fake,&usage)==Failure::None);
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None && Results(arena).count==3);
                r.candidates=1000;
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None);
                assert(Results(arena).count==MaxCandidates && !Results(arena).complete);
            }
            storage.Release(api);storage.Release(api);
            assert(heap.Free()==initial && heap.live.empty() && !storage.Used() && !storage.Blocks());
        }
    }
    ModelHeap normal(true);Storage storage;
    assert(storage.AcquireForInput(normal.Api()) && storage.Blocks()==4);
    auto search=normal.Allocate(0xC0000,8);assert(search.bytes);normal.Release(search);storage.Release(normal.Api());
    ModelHeap corrupt(true);corrupt.badAlignment=true;
    assert(!storage.AcquireForInput(corrupt.Api()) && !storage.CanScatter() && corrupt.requests==1 && corrupt.live.empty());
    // 同じ容量の5領域で一度失敗しても、全返却後に最後の配置だけを再試行する。
    for(int fail=3;fail<8;++fail){ModelHeap h(true,48*1024);Storage candidate;const auto initial=h.Free();h.failAt=fail;
        assert(candidate.AcquireForInput(h.Api()) && candidate.Used()==CompactResidentBytes && h.live.size()==5);
        candidate.Release(h.Api());assert(h.Free()==initial && h.live.empty());}
}

void CompactFallback() {
    // 新しい統合版より余裕を取って116 KiB控除。4/5領域の全容量では不足する。
    for (bool idle : {false,true}) {
        ModelHeap heap(idle,116*1024); Storage storage;
        const auto initial=heap.Free(); const auto api=heap.Api();
        for (unsigned i=0;i<2;++i) {
            assert(storage.AcquireForInput(api)==idle);
            if (idle) {
                const auto arena=storage.View();
                assert(storage.Blocks()==5 && heap.live.size()==5 && storage.Used()==CompactResidentBytes);
                assert(arena.dictionary_capacity==CompactDictionaryBytes && arena.stack.address!=arena.context.address+ContextBytes);
                Rig r; r.external=arena; r.Fill(); rig=&r; Usage usage;
                assert(Prepare(arena,r.Want(),Fake,&usage)==Failure::None && usage.dictionary_bytes<=CompactDictionaryBytes);
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None && Results(arena).count==3);
                r.candidates=1000;
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None);
                assert(Results(arena).count==MaxCandidates && !Results(arena).complete && usage.stack_peak_bytes==256);
            }
            storage.Release(api);storage.Release(api);
            assert(heap.Free()==initial && heap.live.empty() && !storage.Used() && !storage.Blocks());
        }
    }
    // 第三配置の各確保に失敗しても、その分を全返却して第四配置で再試行する。
    for (int fail=6;fail<11;++fail) {
        ModelHeap heap(true,116*1024); Storage storage; const auto initial=heap.Free(); heap.failAt=fail;
        assert(storage.AcquireForInput(heap.Api()) && storage.Used()==TightResidentBytes);
        storage.Release(heap.Api()); assert(heap.Free()==initial && heap.live.empty() && !storage.Used());
    }
    Rig r; rig=&r; auto bad=r.View(); bad.dictionary_capacity=DictionaryBytes-1;
    assert(Prepare(bad,r.Want(),Fake)==Failure::Layout && r.calls.empty());
    std::puts("compact kanji: full dictionary capacity proof, maximum candidates, third-layout rollback: OK");
}

void TightFallback() {
    // 今回の増加より余裕を取った126 KiB控除。第三配置も不足する。
    static_assert(TightDictionaryBytes >= DictionaryUpperBytes + 4096);
    for (bool idle : {false,true}) {
        ModelHeap heap(idle,126*1024); Storage storage;
        const auto initial=heap.Free(); const auto api=heap.Api();
        for (unsigned i=0;i<2;++i) {
            assert(storage.AcquireForInput(api)==idle);
            if (idle) {
                const auto arena=storage.View();
                assert(storage.Blocks()==5 && heap.live.size()==5 && storage.Used()==TightResidentBytes);
                assert(arena.dictionary_capacity==TightDictionaryBytes);
                Rig r; r.external=arena; r.Fill(); rig=&r; Usage usage;
                assert(Prepare(arena,r.Want(),Fake,&usage)==Failure::None && usage.dictionary_bytes<=DictionaryUpperBytes);
                r.candidates=1000;
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None);
                assert(Results(arena).count==MaxCandidates && !Results(arena).complete && usage.stack_peak_bytes==256);
            }
            storage.Release(api); storage.Release(api);
            assert(heap.Free()==initial && heap.live.empty() && !storage.Used());
        }
    }
    // 第四配置の5要求のどこで失敗しても、その分を全返却して第五配置だけ再試行。
    for(int fail=9;fail<14;++fail) {
        ModelHeap heap(true,126*1024); Storage storage; const auto initial=heap.Free(); heap.failAt=fail;
        assert(storage.AcquireForInput(heap.Api()) && storage.Used()==LeanResidentBytes);
        storage.Release(heap.Api()); assert(heap.Free()==initial && heap.live.empty() && !storage.Used());
    }
    std::puts("tight kanji: fourth-layout coexist, full candidates, allocation rollback: OK");
}
void LeanFallback() {
    // 130 KiB控除: 前4配置が入らない時も辞書全体と作業欄を維持する。
    static_assert(LeanDictionaryBytes >= DictionaryUpperBytes + 256);
    for (bool idle : {false,true}) {
        ModelHeap heap(idle,130*1024); Storage storage; const auto initial=heap.Free(); const auto api=heap.Api();
        for (unsigned i=0;i<2;++i) {
            assert(storage.AcquireForInput(api)==idle);
            if (idle) {
                const auto arena=storage.View();
                assert(storage.Blocks()==5 && heap.live.size()==5 && storage.Used()==LeanResidentBytes);
                assert(arena.dictionary_capacity==LeanDictionaryBytes);
                Rig r; r.external=arena; r.Fill(); rig=&r; Usage usage;
                assert(Prepare(arena,r.Want(),Fake,&usage)==Failure::None && usage.dictionary_bytes<=DictionaryUpperBytes);
                r.candidates=1000;
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None);
                assert(Results(arena).count==MaxCandidates && !Results(arena).complete && usage.stack_peak_bytes==256);
            }
            storage.Release(api); storage.Release(api);
            assert(heap.Free()==initial && heap.live.empty() && !storage.Used());
        }
    }
    // 前4配置の各3要求で容量不足。第五配置の各確保を失敗させ完全返却する。
    for(int fail=12;fail<17;++fail) {
        ModelHeap heap(true,130*1024); Storage storage; const auto initial=heap.Free(); heap.failAt=fail;
        assert(!storage.AcquireForInput(heap.Api()) && heap.Free()==initial && heap.live.empty() && !storage.Used());
    }
    std::puts("lean kanji: fifth-layout full dictionary coexist and rollback OK");
}
struct DictionaryReader {
    const Bytes &data;
    std::uint64_t shortAt = UINT64_MAX;
    gohan::game::romfs::Reader Get() {
        return {this, data.size(), [](void *context, std::uint64_t offset, void *out, std::size_t bytes) {
            const auto &self = *static_cast<DictionaryReader *>(context);
            if (offset > self.data.size() || bytes > self.data.size() - offset) return false;
            if (offset <= self.shortAt && self.shortAt - offset < bytes) {
                // 一部だけ上書きして失敗する読み取りも、CRC合格扱いにならない。
                if (bytes) std::memcpy(out, self.data.data() + offset, bytes - 1);
                return false;
            }
            std::memcpy(out, self.data.data() + offset, bytes);
            return true;
        }};
    }
};
const std::uint8_t *InPiece(const Arena &arena, unsigned i, std::uint32_t address, std::uint32_t bytes) {
    const auto region = arena.pieces->region[i];
    const auto cap = PieceBytes(i, arena.pieces->layout[i].bytes);
    assert(address >= region.address && address - region.address <= cap && bytes <= cap - (address - region.address));
    return region.bytes + address - region.address;
}

void ScatteredFallback() {
    // 原資料に近い合計と異なる偏り。実ファイルの大きさを定数にしない。
    constexpr std::uint32_t Sizes[][6] = {
        {0x18000,0x40000,0x12000,0x2000,0xA5000,0xE0000},
        {0x8000,0x18000,0xC000,0x4000,0x18000,0x1AA000},
        {0x8000,0x18000,0xC000,0x4000,0x18000,0x1AB588}
    };
    for (const auto &sizes : Sizes) {
        Rig r; rig=&r;
        r.dictionary=kanji_fixture::MakeDictionary(DictionaryBytes,sizes);
        DictionaryReader source{r.dictionary.bytes}; DictionaryLayout layout{};
        assert(InspectDictionaries(source.Get(),layout));
        const auto crc=Crc32(r.dictionary.bytes);
        unsigned expectedBytes=ContextBytes+ImageBytes+StackBytes+sizeof(Output);
        for (unsigned i=0;i<DictionaryCount;++i) {
            assert(layout[i].offset==r.dictionary.offsets[i] && layout[i].bytes==sizes[i]);
            expectedBytes+=PieceBytes(i,sizes[i]);
        }
        assert(expectedBytes<=LeanResidentBytes);
        // 前回の静的領域増加見積り152454Bに更に70KB以上の余裕を置いた空き模型。
        for (unsigned extra : {152454u, 202454u, 230400u}) {
            ModelHeap heap(true,extra,true); Storage storage; const auto api=heap.Api(); const auto initial=heap.Free();
            for (unsigned retry=0;retry<2;++retry) {
                assert(!storage.AcquireForInput(api) && storage.CanScatter() && heap.live.empty());
                assert(storage.AcquireScattered(api,layout) && !storage.CanScatter());
                assert(storage.Blocks()==10 && heap.live.size()==10 && storage.Used()==expectedBytes);
                auto arena=storage.View();
                r.external=arena; r.calls.clear(); r.synced=0;
                // 全体CRC未確認のままでは準備を受けない。
                r.Fill(); assert(Prepare(arena,r.Want(),Fake)==Failure::Layout && r.calls.empty());
                assert(LoadScatteredDictionaries(arena,source.Get(),crc));
                r.Fill(); Usage usage{};
                assert(Prepare(arena,r.Want(),Fake,&usage)==Failure::None);
                for (const auto &item : Table)
                    assert(Word(arena.image.bytes + item.site - Base) == item.value + arena.image.address - Base);
                // 6辞書すべてが原本バイト列であり、独立領域内の前置・内部番地・作業欄が正しい。
                constexpr unsigned order[]={4,5,2,3,1};
                for (unsigned j=0;j<5;++j) {
                    const unsigned i=order[j]; const auto region=arena.pieces->region[i];
                    const auto *handle=InPiece(arena,i,r.boundHandles[j],4);
                    const auto dataAddress=region.address+4;
                    if (i==4 || i==5 || i==1) {
                        assert(Word(handle)==0x50000 && Word(handle+4)==sizes[i] && Word(handle+16)==dataAddress);
                        assert(Word(handle+20)==dataAddress+0x80+i && Word(handle+56)==dataAddress+0x80+6*16+i);
                        assert(Word(handle+36)==region.address && Word(handle+52)==region.address);
                        const auto *work=InPiece(arena,i,r.boundWork[j],DictionaryWorkBytes);
                        assert(std::all_of(work,work+DictionaryWorkBytes,[](auto b){return b==0;}));
                    } else assert(r.boundHandles[j]==dataAddress && !r.boundWork[j]);
                }
                for (unsigned i=0;i<DictionaryCount;++i) {
                    const auto region=arena.pieces->region[i];
                    assert(!Word(region.bytes));
                    assert(!std::memcmp(region.bytes+4,&r.dictionary.bytes[r.dictionary.offsets[i]],sizes[i]));
                }
                for(unsigned i=0;i<3;++i)
                    assert(Word(arena.context.bytes+236+720+4*i)==arena.pieces->region[0].address+4);
                r.candidates=1000;
                assert(Convert(arena,std::u16string_view(u"かな"),Fake,&usage)==Failure::None);
                assert(Results(arena).count==300 && !Results(arena).complete && usage.stack_peak_bytes==256);
                assert(Results(arena).text[299][0]==char16_t(0x4E00+299));
                std::printf("scatter: deduction %u free %u -> %u largest %u resident %u dict %u\n",
                    extra, initial,heap.Free(),heap.Largest(),storage.Used(),usage.dictionary_bytes);
                storage.Release(api);storage.Release(api);r.external={};
                assert(heap.Free()==initial && heap.live.empty() && !storage.Used() && !storage.Blocks());
            }
        }
        for (unsigned fail=0;fail<DictionaryCount+4;++fail) {
            ModelHeap heap(true,230400,true); Storage storage; const auto initial=heap.Free(); const auto api=heap.Api();
            assert(!storage.AcquireForInput(api));
            heap.failAt=heap.requests+static_cast<int>(fail);
            assert(!storage.AcquireScattered(api,layout) && heap.Free()==initial && heap.live.empty() && !storage.Used());
            heap.failAt=-1;
            assert(!storage.AcquireForInput(api) && storage.AcquireScattered(api,layout)); storage.Release(api);
            assert(heap.Free()==initial && heap.live.empty());
        }
        ModelHeap heap(true,230400,true); Storage storage; const auto api=heap.Api(); const auto initial=heap.Free();
        assert(!storage.AcquireForInput(api));
        auto bad=layout;bad[1]=bad[0];
        assert(!storage.AcquireScattered(api,bad) && heap.Free()==initial);
        assert(!storage.AcquireForInput(api));
        heap.badAlignment=true;assert(!storage.AcquireScattered(api,layout) && heap.Free()==initial && heap.live.empty());heap.badAlignment=false;
        assert(!storage.AcquireForInput(api) && storage.AcquireScattered(api,layout));
        r.external=storage.View();r.calls.clear();r.synced=0;
        assert(!LoadScatteredDictionaries(r.View(),source.Get(),crc^1)); r.Fill();
        assert(Prepare(r.View(),r.Want(),Fake)==Failure::Layout && r.calls.empty());
        source.shortAt=0x22000;
        assert(!LoadScatteredDictionaries(r.View(),source.Get(),crc));r.Fill();
        assert(Prepare(r.View(),r.Want(),Fake)==Failure::Layout && r.calls.empty());
        source.shortAt=UINT64_MAX;
        assert(LoadScatteredDictionaries(r.View(),source.Get(),crc));
        // CRC合格後に内部番地が不正なら、コード呼出し前に拒否する。
        auto *data=r.View().pieces->region[4].bytes+4; data[0]='X';r.Fill();
        assert(Prepare(r.View(),r.Want(),Fake)==Failure::Layout && r.calls.empty());
        assert(LoadScatteredDictionaries(r.View(),source.Get(),crc));
        // 範囲外の相対番地もネイティブ実行前に拒否する。
        auto *badPointer=r.View().pieces->region[4].bytes+4+0x64;
        badPointer[0]=0xFF;badPointer[1]=0xFF;badPointer[2]=0xFF;badPointer[3]=0xFF;r.Fill();
        assert(Prepare(r.View(),r.Want(),Fake)==Failure::Layout && r.calls.empty());
        storage.Release(api);r.external={};assert(heap.Free()==initial && heap.live.empty());
        ModelHeap active(false,230400,true); Storage refused;
        assert(!refused.AcquireForInput(active.Api()) && !refused.AcquireScattered(active.Api(),layout) && active.live.empty());
    }
    std::puts("scatter kanji: full dictionaries, 300 candidates, relocated per-file pointers, bad CRC/read, 10 allocation rollback OK");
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
int main() { PrepareAndConvert(); RejectedInput(); UnpackEdges(); FragmentedStorage(); CoexistFallback(); CompactFallback(); TightFallback(); LeanFallback(); ScatteredFallback(); RealTable(); }
