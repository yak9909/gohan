#include "game/room_icons.hpp"
#include <algorithm>
#include <cstring>
#include <new>

namespace gohan::game {
namespace {
constexpr const char *FileName = "hhd_icons.bin";
constexpr unsigned MaxCount = 8192, PerBatch = 6; // 1 回の作業で読む枚数
constexpr char Magic[8] = {'H', 'H', 'D', 'I', 'C', 'N', '1', 0};
struct Header {
    char magic[8];
    std::uint32_t version, count, index_at, entry_bytes, data_at, icon_bytes;
};
static_assert(sizeof(Header) == 32);
} // namespace

struct RoomIcons::Batch {
    RoomIcons *owner;
    char path[96];
    unsigned count = 0;
    unsigned slot[PerBatch];
    std::uint16_t icon[PerBatch];
    core::files::Part part[PerBatch];
    std::uint8_t pixels[PerBatch][Bytes];
    Flush flush;
    static void Work(void *p) {
        auto &b = *static_cast<Batch *>(p);
        core::files::ReadParts(b.path, {b.part, b.count});
    }
    static void Done(void *p) {
        auto *b = static_cast<Batch *>(p);
        if (auto *o = b->owner) {
            o->batch_ = nullptr;
            for (unsigned i = 0; i < b->count; ++i) {
                const auto slot = b->slot[i];
                if (!o->memory_ || o->want_[slot] != b->icon[i]) continue; // 読んでいる間に要らなくなった
                if (!b->part[i].ok) { o->failed_[slot] = b->icon[i]; continue; }
                auto *target = o->memory_ + slot * Bytes;
                std::memcpy(target, b->pixels[i], Bytes);
                b->flush(target, unsigned(Bytes));
                o->have_[slot] = b->icon[i];
            }
        }
        delete b;
    }
    static void Discard(void *p) { delete static_cast<Batch *>(p); }
};

RoomIcons::~RoomIcons() {
    if (batch_) batch_->owner = nullptr;
}
// 見出しと索引だけを読み、索引だけを返す。順番と位置も確かめ、壊れた束で範囲の外を読まない。
core::files::Buffer RoomIcons::LoadIndex(const char *path, std::size_t limit) {
    Header head{};
    core::files::Part first{0, sizeof(head), &head};
    std::uint64_t size = 0;
    core::files::ReadParts(path, {&first, 1}, &size);
    if (!first.ok || std::memcmp(head.magic, Magic, sizeof(Magic)) || head.version != 1 || head.entry_bytes != sizeof(Entry) ||
        head.icon_bytes != Bytes || !head.count || head.count > MaxCount || head.count * sizeof(Entry) > limit ||
        std::uint64_t(head.index_at) + head.count * sizeof(Entry) > head.data_at ||
        std::uint64_t(head.data_at) + std::uint64_t(head.count) * Bytes > size)
        return {};
    core::files::Buffer index;
    index.size = head.count * sizeof(Entry);
    index.data.reset(new (std::nothrow) std::uint8_t[index.size]);
    if (!index.data) return {};
    core::files::Part rows{head.index_at, std::uint32_t(index.size), index.data.get()};
    core::files::ReadParts(path, {&rows, 1});
    if (!rows.ok) return {};
    const auto *entry = reinterpret_cast<const Entry *>(index.data.get());
    for (unsigned i = 0; i < head.count; ++i)
        if ((i && entry[i].id <= entry[i - 1].id) || entry[i].offset < head.data_at || std::uint64_t(entry[i].offset) + Bytes > size)
            return {};
    return index;
}
const RoomIcons::Entry *RoomIcons::Find(std::uint16_t icon) const {
    const auto *begin = reinterpret_cast<const Entry *>(index_.data.get());
    const auto *end = begin + index_.size / sizeof(Entry);
    const auto *at = std::lower_bound(begin, end, icon, [](const Entry &entry, std::uint16_t id) { return entry.id < id; });
    return at != end && at->id == icon ? at : nullptr;
}
void RoomIcons::Request() {
    if (state_ != State::Ready) state_ = State::Loading;
}
void RoomIcons::SetMemory(void *memory) {
    memory_ = static_cast<std::uint8_t *>(memory);
    std::fill_n(want_, Slots, 0);
    std::fill_n(have_, Slots, 0);
    std::fill_n(failed_, Slots, 0);
}
void RoomIcons::Want(unsigned slot, std::uint16_t icon) {
    if (slot >= Slots || want_[slot] == icon) return;
    want_[slot] = icon;
    have_[slot] = failed_[slot] = 0;
}
const void *RoomIcons::Ready(unsigned slot, std::uint16_t icon) const {
    return memory_ && slot < Slots && icon && have_[slot] == icon ? memory_ + slot * Bytes : nullptr;
}
void RoomIcons::Poll(Flush flush) {
    using Load = core::files::AsyncLoad::State;
    char path[96];
    if (state_ == State::Loading) {
        if (!started_) {
            if (core::files::CommonPath(path, sizeof(path), FileName))
                started_ = load_.Start(path, MaxCount * sizeof(Entry), LoadIndex);
            return;
        }
        if (load_.GetState() != Load::Ready) return;
        load_.Take(index_);
        started_ = false;
        state_ = index_ ? State::Ready : State::Failed;
    }
    if (state_ != State::Ready || !memory_ || batch_) return;
    Batch *batch = nullptr;
    for (unsigned i = 0; i < Slots; ++i) {
        if (!want_[i] || have_[i] == want_[i] || failed_[i] == want_[i]) continue;
        const auto *entry = Find(want_[i]);
        if (!entry) { failed_[i] = want_[i]; continue; }
        if (!batch) {
            batch = new (std::nothrow) Batch;
            if (!batch) return;
        }
        const auto n = batch->count++;
        batch->slot[n] = i;
        batch->icon[n] = want_[i];
        batch->part[n] = {entry->offset, std::uint32_t(Bytes), batch->pixels[n]};
        if (batch->count == PerBatch) break;
    }
    if (!batch) return;
    batch->owner = this;
    batch->flush = flush;
    if (!core::files::CommonPath(batch->path, sizeof(batch->path), FileName) ||
        !core::jobs::Submit({batch, Batch::Work, Batch::Done, Batch::Discard})) {
        delete batch; // 列が満杯なら次のフレームでやり直す
        return;
    }
    batch_ = batch;
}
} // namespace gohan::game
