#include "game/building_shapes.hpp"
#include "core/jobs.hpp"
#include "game/generated/api.hpp"
#include "game/memory.hpp"
#include "game/romfs.hpp"
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

namespace gohan::game::shapes {
namespace {
using namespace generated;
constexpr unsigned MaxShapes = 64;
struct Entry { std::uint16_t id; bool ready, loading, failed; Shape shape; }; // failed: 読めず 1 マスのまま
std::vector<Entry> entries;
unsigned revision = 0; // 形を読み終えるたびに進む
const Shape single = [] { Shape s; s.count = 1; return s; }();

// 花を植えられない = 属性コードごとの表が 0（0xFF 以上は 0 番を引く）。表はゲームのメモリから読む。
bool Blocks(std::uint8_t code) {
    const auto *table = reinterpret_cast<const std::uint8_t *>(kFieldAttrCanPlantFlowerTable_addr);
    return table[code >= sizeof(kFieldAttrCanPlantFlowerTable_t) ? 0 : code] == 0;
}
Entry *Find(std::uint16_t id) {
    for (auto &e : entries) if (e.id == id) return &e;
    return nullptr;
}
Entry &Make(std::uint16_t id) {
    // 呼び手が形の参照を持つ間に動かないよう、先に上限まで取っておく。
    if (entries.capacity() < MaxShapes) entries.reserve(MaxShapes);
    if (entries.size() >= MaxShapes) {
        for (auto it = entries.begin(); it != entries.end(); ++it)
            if (!it->loading) { entries.erase(it); break; }
    }
    entries.push_back({id, false, false, false, single});
    return entries.back();
}
struct Load { std::uint16_t id; char path[96]; std::uint8_t data[FootprintBytes]; bool ok; };

// 名前の無い建物（家）は、村にある実物の位置でゲームの足元データを写す（読み込み済み）。
bool FromGame(std::uint16_t id, Shape &out) {
    town::Slot slots[town::Slots];
    if (!town::ReadSlots(slots)) return false;
    for (const auto &s : slots) {
        if (s.id != id) continue;
        const auto *fp = reinterpret_cast<const std::uint8_t *(*)(unsigned, unsigned, unsigned)>(Building_GetFootprint_addr)(s.x, s.y, id);
        if (!fp || !memory::Readable(reinterpret_cast<std::uintptr_t>(fp), FootprintBytes)) return false;
        FromFootprint(fp, Blocks, out);
        return true;
    }
    return false;
}
void Start(Entry &e) {
    const char *name = town::NameOf(e.id);
    if (!*name) {
        Shape s;
        e.failed = !FromGame(e.id, s);
        if (!e.failed) e.shape = s;
        e.ready = true;
        return;
    }
    auto *job = new (std::nothrow) Load{e.id, {}, {}, false};
    if (!job) return; // 次に引いた時にもう一度
    std::snprintf(job->path, sizeof(job->path), "Strc/data/%s.bin", name);
    e.loading = core::jobs::Submit({job,
        [](void *p) {
            auto *j = static_cast<Load *>(p);
            const auto buffer = romfs::ReadAll(j->path, FootprintBytes);
            j->ok = buffer.data && buffer.size == FootprintBytes;
            if (j->ok) std::memcpy(j->data, buffer.data.get(), FootprintBytes);
        },
        [](void *p) {
            auto *j = static_cast<Load *>(p);
            if (auto *e = Find(j->id)) {
                if (j->ok) FromFootprint(j->data, Blocks, e->shape);
                e->failed = !j->ok;
                e->ready = true;
                e->loading = false;
                ++revision;
            }
            delete j;
        },
        [](void *p) {
            auto *j = static_cast<Load *>(p);
            if (auto *e = Find(j->id)) e->loading = false; // 取り消された: 次に引いた時にもう一度
            delete j;
        }});
    if (!e.loading) delete job; // 待ち行列が一杯・取り合い: 次に引いた時にもう一度（ready にしない）
}
} // namespace

const Shape &ShapeOf(std::uint16_t id) {
    auto *e = Find(id);
    if (!e) { e = &Make(id); Start(*e); }
    else if (!e->ready && !e->loading) Start(*e);
    return e->shape;
}
void Preload(std::uint16_t id) { ShapeOf(id); }
unsigned Revision() { return revision; }
void ForgetFailed() {
    for (auto it = entries.begin(); it != entries.end();) it = it->failed && !it->loading ? entries.erase(it) : it + 1;
}
} // namespace gohan::game::shapes
