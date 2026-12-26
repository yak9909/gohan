#include "game/item_model.hpp"
#ifdef GOHAN_DEV
#include "core/crc32.hpp"
#include "core/jobs.hpp"
#include "core/sync.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/item_model_fetch.hpp"
#include "game/item_model_meshes.hpp"
#include "game/memory.hpp"
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <utility>

namespace gohan::game::item_model {
namespace {
using Address = std::uintptr_t;
template <class T> T &At(Address base, std::uint32_t offset) { return *reinterpret_cast<T *>(base + offset); }
struct ItemWord { std::uint16_t id, flags; };

// 部品ごとの「モデルの置き場」。枠が 2 つあり、交互に使う。仮想表の 5 番目が場面の始めの読み込み、6 番目が裏での読み込み。
enum Bank { Accessory, Headwear, Tool };
struct BankInfo { Address first, load; std::uint32_t holder; };
constexpr BankInfo banks[] = {{0x00270C38, 0x00270E98, 56}, {0x0023D0E4, 0x0023D528, 108}, {0x006BDDD0, 0x006C0338, 96}};
constexpr std::uint32_t HolderStride = 276, AllocatorStride = 8, Allocator = 4;
// 資源の入れ物の中の、ファイルの読み込み。
constexpr std::uint32_t Request = 28, RequestHeap = 204, RequestData = 208, RequestSize = 212, RequestChunk = 220, RequestDone = 224, RequestAlign = 228, RequestState = 232;
constexpr std::uint8_t Loaded = 3;
constexpr std::uint32_t HeapAllocate = 24, HeapLargest = 64; // 後の 2 つは仮想表の中
constexpr Address SetPlace = 0x004EA070; // 頂点と画像の置き場所を決める
constexpr Address WornPart = 0x0076A2E4, ItemKind = 0x00311938, InTable = 0x002FCB40, IsMiiMask = 0x0076BBFC, IsDesign = 0x0076A390, HasDesign = 0x0076A1FC;
constexpr Address SharedLuts[] = {0x00A123BC, 0x00AA91A0}; // アイテムとプレイヤーの、共有の LUT の入れ物
constexpr CodeCheck Checks[] = {{0x00270C38, 32, 0x599A78E2}, {0x00270E98, 32, 0xA5FFD7A6}, {0x0023D0E4, 32, 0xCD106384}, {0x0023D528, 32, 0xAC1DD213},
                                {0x006BDDD0, 32, 0x3B10D9E1}, {0x006C0338, 32, 0xE4968B55}, {0x00569BA0, 32, 0xA0AA56C4}, {0x00139574, 32, 0x298B20B3},
                                {generated::GpuCache_QueueFlushRange_addr, 32, 0xB19D3837}, {WornPart, 32, 0xA0100795}, {ItemKind, 32, 0x34A2CB78},
                                {InTable, 32, 0x72C36017}, {generated::ItemParam_GetRecord_addr, 32, 0x54BB9F84}, {IsMiiMask, 32, 0xCA716A9D}, {IsDesign, 32, 0x9140A0A4}, {HasDesign, 32, 0x07F3006D}};
constexpr std::uint32_t Alignment = 128;
// ゲーム全体の置き場から借りる時に、連続で残す分。場面の始めは、この後にまだ多くの物が読まれる。
constexpr std::uint32_t KeepFree = 256 * 1024, KeepFreeAtStart = 512 * 1024, MaxBorrowed = 384 * 1024;
constexpr std::uint32_t ToolExtra = 8 * 1024; // 道具だけが置き場に作る、アニメと光の分
constexpr Address ModelNames = 0x0086BD78; // アイテムの番号順の、モデルのファイルの名前
constexpr unsigned ModelNameCount = 5931;
constexpr std::uint16_t FirstModel = 0x2000;
constexpr int PartHeadwear = 1, PartAccessory = 2, PartTool = 7, KindAccessory = 1, KindTwoModels = 3, KindMaterialAnim = 0x11;

core::SpinMutex mutex;
std::vector<Source> sources;
Reader reader = nullptr;
// 持ち替えの時に裏で読んだ中身。渡すと、ゲームの置き場に写しができるので、少しの間だけ持つ。
Fetch fetch;
core::files::Buffer fetched;
unsigned generation = 0; // sources を替えるたびに進む
bool wired = false;
// 渡した中身。読み込みの欄がまだ同じ番地を指している間は、ゲームが使っている。
struct Given { Address request = 0, data = 0; std::uint32_t borrowed = 0; };
Given given[24]{};
bool Live(const Given &g) { return g.request && memory::Readable(g.request, RequestState + 1) && At<const std::uint32_t>(g.request, RequestData) == g.data; }
struct Note { Trouble trouble; std::uint16_t id; };
Note notes[8];
unsigned note_count = 0;

void Post(Trouble trouble, std::uint16_t id) {
    for (unsigned i = 0; i < note_count; ++i) if (notes[i].id == id) return;
    if (note_count < std::size(notes)) notes[note_count++] = {trouble, id};
}
std::uint64_t Now() { return svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000); }
// 調べた時と同じ中身を読む。違えば空。LUT は引かないので、場面の始めに共有の LUT がまだ無くても確かめられる。
core::files::Buffer Read(const Source &source) {
    auto file = reader(source);
    if (file) TieMissingMeshes(file.data.get(), file.size);
    if (!file || file.size != source.size || core::Crc32({file.data.get(), file.size}) != source.crc) return {};
    return file;
}
struct Job {
    Source source;
    unsigned generation = 0;
    core::files::Buffer file;
};
void Arrived(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    while (!mutex.TryLock()) svcSleepThread(1000000); // 持ち主は、場面の始めに読んでいるゲームのスレッドのことがある
    const bool ok = bool(job->file);
    if (fetch.Arrive(ok, job->generation == generation, Now())) fetched.data.swap(job->file.data), fetched.size = job->file.size;
    mutex.Unlock();
}
bool Submit(const Source &source) {
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job{source, generation, {}});
    if (!job || !core::jobs::Submit({job.get(), [](void *p) { auto &j = *static_cast<Job *>(p); j.file = Read(j.source); }, Arrived, [](void *p) { delete static_cast<Job *>(p); }})) return false;
    job.release();
    return true;
}
bool Ask(Address function, const ItemWord *item) { return reinterpret_cast<int (*)(const ItemWord *)>(function)(item) != 0; }
int Value(Address function, const ItemWord *item) { return reinterpret_cast<int (*)(const ItemWord *)>(function)(item); }
std::uint32_t Largest(Address heap) { return reinterpret_cast<std::uint32_t (*)(Address, int)>(At<const std::uint32_t>(At<const std::uint32_t>(heap, 0), HeapLargest))(heap, Alignment); }
// ゲームがこの枠に読み込むのは、下の条件の時だけ。読まない物に中身を渡すと、返す人がいなくなる。
bool WillLoad(Bank bank, const ItemWord *item) {
    if (!Ask(InTable, item) || Ask(IsDesign, item) || Ask(HasDesign, item)) return false;
    if (bank == Accessory) return Value(ItemKind, item) == KindAccessory;
    if (bank == Tool) return Value(WornPart, item) == PartTool;
    return !Ask(IsMiiMask, item);
}
// 道具は、種類で決まったアニメを確かめずに付ける。
bool ToolFits(const Report &report, const ItemWord *item) {
    const int kind = Value(ItemKind, item);
    return report.skeletal && !report.player_lut && (kind != KindTwoModels || report.models >= 2) && (kind != KindMaterialAnim || report.material_anims);
}
// 戻り値が真なら、まだ読んでいる。ゲームにも「まだ」と返して、次のフレームに聞き直してもらう。
bool Give(Bank bank, bool start, Address holder, Address heap, const ItemWord *item) {
    const auto request = holder + Request;
    if (At<const std::uint8_t>(request, RequestState) || At<const std::uint32_t>(holder, 4) || !memory::IsHeapPointer(heap)) return false; // もう読み始めている
    const auto source = std::find_if(sources.begin(), sources.end(), [&](const Source &s) { return std::find(s.ids.begin(), s.ids.end(), item->id & 0x7FFF) != s.ids.end(); });
    if (source == sources.end() || !WillLoad(bank, item)) return false;
    const auto refuse = [&](Trouble trouble) { Post(trouble, source->id); return false; };
    const auto &report = source->report;
    if (bank == Tool && !ToolFits(report, item)) return refuse(Trouble::WrongKind);
    const auto size = source->size, need = report.need + (bank == Tool ? ToolExtra : 0);
    // 組み立ては、部品の置き場で行う。ファイルも入ればそこへ置き、入らなければゲーム全体の置き場から借りる（部品の置き場の親は、ちょうどの大きさで空きが無い）。
    // 返すのは、ゲームの後始末がここで書く置き場へ行う。
    const std::uint32_t room = Largest(heap);
    if (room < need) return refuse(Trouble::NoRoom);
    auto *entry = std::find_if(std::begin(given), std::end(given), [](const Given &g) { return !Live(g); });
    if (entry == std::end(given)) return refuse(Trouble::NoRoom);
    Address owner = heap;
    if (room < need + size + Alignment) {
        std::uint32_t borrowed = 0;
        for (const auto &g : given) if (Live(g)) borrowed += g.borrowed;
        owner = At<const std::uint32_t>(generated::g_ParentHeap_addr, 0);
        if (!memory::IsHeapPointer(owner) || At<const std::uint32_t>(owner, 0) != generated::vtbl_sead_ExpHeap_addr || borrowed + size > MaxBorrowed ||
            Largest(owner) < size + (start ? KeepFreeAtStart : KeepFree)) return refuse(Trouble::NoRoom);
    }
    core::files::Buffer now; // 場面の始めは待ってもらえないので、暗転の間にこの場で読む
    if (start) {
        now = Read(*source);
        if (!now) return refuse(Trouble::Unread);
    } else switch (fetch.Ask(source->id, Now())) {
    case Fetch::Answer::Read:
        fetched = {};
        if (!Submit(*source)) fetch.Refused();
        return true;
    case Fetch::Answer::Wait: return true;
    case Fetch::Answer::Failed: return refuse(Trouble::Unread);
    case Fetch::Answer::Have: break;
    }
    const auto data = Fill(holder, owner, start ? now : fetched);
    if (!data) return refuse(Trouble::NoRoom);
    *entry = {request, data, owner == heap ? 0 : size};
    return false;
}
// 回って待たない。ゲームのスレッドどうしが、同じコアで待ち合うと止まる。sleeps: 1 ミリ秒ずつ休んで試し直す回数。
struct Try {
    explicit Try(unsigned sleeps = 0) : held(Take(sleeps)) {}
    static bool Take(unsigned sleeps) {
        while (!mutex.TryLock()) {
            if (!sleeps--) return false;
            svcSleepThread(1000000);
        }
        return true;
    }
    const bool held;
    ~Try() { if (held) mutex.Unlock(); }
};
template <Bank Which, bool First> int Enter(Address bank, const ItemWord *item, unsigned slot) {
    {
        const unsigned at = slot < 2 ? slot : 0;
        const Try lock(First ? 200 : 0);
        if (!First && !lock.held) return 0; // まだ。次のフレームに聞き直してもらう
        if (lock.held && !sources.empty() && Give(Which, First, bank + banks[Which].holder + HolderStride * at, At<const std::uint32_t>(bank + Allocator + AllocatorStride * at, 4), item)) return 0;
    }
    return reinterpret_cast<int (*)(Address, const ItemWord *, unsigned)>(First ? banks[Which].first : banks[Which].load)(bank, item, slot);
}
template <Bank Which, bool First> std::uint32_t Entry() { return std::uint32_t(reinterpret_cast<Address>(&Enter<Which, First>)); }
const PatchWord words[] = {{0x008E98C8, Entry<Accessory, true>(), 0xC7044453}, {0x008E98CC, Entry<Accessory, false>(), 0x89EB8938},
                           {0x008E89C0, Entry<Headwear, true>(), 0x4B794B22}, {0x008E89C4, Entry<Headwear, false>(), 0x7129D877},
                           {0x008F3224, Entry<Tool, true>(), 0x0448728A}, {0x008F3228, Entry<Tool, false>(), 0xDFD595A0}};
PatchSet patches(NativePatchMemory(), words);

void (*placed)(Address holder) = nullptr;
// 部品ごとの VRAM は数 KB しか無く、ゲームは足りない時を調べずに書き込む。渡した物は、読んだ場所のまま使わせる。
__attribute__((noinline)) int Place(Address holder, unsigned images, unsigned vertices, unsigned indices) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (placed) placed(holder);
    const auto data = At<const std::uint32_t>(holder, 8);
    if (data && std::any_of(std::begin(given), std::end(given), [&](const Given &g) { return g.data == data && g.request == holder + Request; })) {
        constexpr unsigned InPlace = 0x10000;
        return hook.OriginalFunction<int>(holder, InPlace, InPlace, InPlace);
    }
    return hook.OriginalFunction<int>(holder, images, vertices, indices);
}
const HookSpec hooks[] = {{{SetPlace, 32, 0xB3F9991A}, reinterpret_cast<Address>(Place), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);

// 1 = アイテムの側、2 = プレイヤーの側だけ。道具の組み立ては、プレイヤーの側を見ない。
int SharedLut(const char *file, const char *table) {
    for (int i = 0; i < 2; ++i) {
        const auto data = At<const std::uint32_t>(SharedLuts[i], 8);
        if (!memory::Readable(data, 0x20)) continue;
        const auto size = At<const std::uint32_t>(data, 0x0C);
        if (memory::Readable(data, size) && Cgfx(reinterpret_cast<const std::uint8_t *>(data), size).HasLut(file, table)) return i + 1;
    }
    return 0;
}
} // namespace

Address Fill(Address holder, Address heap, const core::files::Buffer &file) {
    const auto size = std::uint32_t(file.size);
    const auto request = holder + Request;
    const auto data = reinterpret_cast<Address (*)(Address, std::uint32_t, int)>(At<const std::uint32_t>(At<const std::uint32_t>(heap, 0), HeapAllocate))(heap, size, Alignment);
    if (!data) return 0;
    std::memcpy(reinterpret_cast<void *>(data), file.data.get(), size); // 組み立てが書き換えるので、毎回写す
    reinterpret_cast<generated::GpuCache_QueueFlushRange_t>(generated::GpuCache_QueueFlushRange_addr)(reinterpret_cast<const void *>(data), size);
    At<std::uint32_t>(request, RequestHeap) = heap;
    At<std::uint32_t>(request, RequestData) = data;
    At<std::uint32_t>(request, RequestSize) = At<std::uint32_t>(request, RequestChunk) = At<std::uint32_t>(request, RequestDone) = size;
    At<std::uint32_t>(request, RequestAlign) = Alignment;
    At<std::uint8_t>(request, RequestState + 1) = At<std::uint8_t>(request, RequestState + 2) = 0;
    reinterpret_cast<void (*)(Address)>(At<const std::uint32_t>(At<const std::uint32_t>(request, 0), 8))(request); // 読み終わりの知らせ
    At<std::uint8_t>(request, RequestState) = Loaded;
    return data;
}
bool Supports(std::uint16_t id) {
    const ItemWord item{id, 0};
    if (!wired || !Ask(InTable, &item) || Ask(IsDesign, &item) || Ask(HasDesign, &item) || Ask(IsMiiMask, &item)) return false;
    const int part = Value(WornPart, &item);
    return part == PartHeadwear || (part == PartAccessory && Value(ItemKind, &item) == KindAccessory) || part == PartTool;
}
bool Fits(const Model &model, std::uint16_t id) {
    const ItemWord item{id, 0};
    return !model.report.problem && Supports(id) && (Value(WornPart, &item) != PartTool || ToolFits(model.report, &item));
}
model_preview::Stage StageOf(std::uint16_t id) {
    if (!Supports(id)) return model_preview::Stage::Plain;
    const ItemWord item{id, 0};
    const auto *record = reinterpret_cast<const generated::ItemParamRecord *(*)(const ItemWord *)>(generated::ItemParam_GetRecord_addr)(&item);
    return record ? model_preview::StageOfKind(record->furnitureFamily, unsigned(Value(ItemKind, &item))) : model_preview::Stage::Plain;
}
const char *ModelName(std::uint16_t id) {
    const auto *name = wired && id >= FirstModel && id < FirstModel + ModelNameCount ? reinterpret_cast<const char *const *>(ModelNames)[id - FirstModel] : nullptr;
    return name ? name : "";
}
std::vector<std::uint16_t> SameModel(std::uint16_t id) {
    std::vector<std::uint16_t> out{id};
    const auto *name = ModelName(id);
    if (!*name) return out;
    for (unsigned i = 0; i < ModelNameCount; ++i)
        if (const auto other = std::uint16_t(FirstModel + i); other != id && !std::strcmp(ModelName(other), name)) out.push_back(other);
    return out;
}
void SetPlaced(void (*before)(Address)) { placed = before; }
Result Wire(Reader read) {
    reader = read;
    wired = reader && VerifyNative(Checks) && patches.Wire() == Result::Ok && batch.Wire() == Result::Ok;
    return wired ? Result::Ok : Result::Unsupported;
}
void Inspect(Model &model) {
    if (model.file) TieMissingMeshes(model.file.data.get(), model.file.size);
    model.report = Check(model.file.data.get(), model.file.size, SharedLut);
}
Source Keep(const Model &model, std::string path, bool tidy, bool scale) {
    return {model.id, model.ids, std::move(path), tidy, scale, model.report, std::uint32_t(model.file.size), core::Crc32({model.file.data.get(), model.file.size})};
}
Result Use(std::vector<Source> next) {
    if (!wired) return Result::Unsupported;
    const bool on = !next.empty();
    if (!on) if (const auto result = patches.Set(false); result != Result::Ok) return result;
    {
        const Try lock;
        if (!lock.held) return Result::NotReady; // 読み込みの最中。もう一度頼んでもらう
        sources.swap(next);
        ++generation;
        fetch.Renew();
        fetched = {};
    }
    if (!on) return Result::Ok;
    return patches.Set(true); // 失敗したら、差し替えの入口が無いので、持っているだけになる
}
void Step() {
    if (const Try lock; lock.held && fetch.Expire(Now())) fetched = {};
}
bool Active() { return patches.IsApplied(); }
bool Take(Trouble &trouble, std::uint16_t &id) {
    const Try lock;
    if (!lock.held || !note_count) return false;
    trouble = notes[--note_count].trouble;
    id = notes[note_count].id;
    return true;
}
void Shutdown() {
    patches.Shutdown();
    batch.Shutdown();
    if (const Try lock; lock.held) sources.clear(), fetched = {}; // 止めた間なので、持ち主を待たない
}
} // namespace gohan::game::item_model
#endif
