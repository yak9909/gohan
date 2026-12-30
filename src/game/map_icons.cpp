#include "game/map_icons.hpp"
#include "core/jobs.hpp"
#include "game/darc.hpp"
#include "game/hook_batch.hpp"
#include "game/item_names.hpp"
#include "game/memory.hpp"
#include "game/romfs_pictures.hpp"
#include <algorithm>
#include <cstring>
#include <new>
#include <string>

namespace gohan::game::map {
namespace {
constexpr std::uintptr_t IconName = 0x00535110; // (アイテム) → 絵の名前。表の中の、変わらない文字列
constexpr CodeCheck Checks[] = {{IconName, 48, 0x33C9227F}};
constexpr const char *IconArc = "Layout/ItemWin/item_icon_tex.arc", *Leaf = "icn_000";
constexpr std::uint32_t FileBytes = IconBytes + grass::PictureTail, FirstItem = 0x2000;
constexpr std::uint32_t OwnKeys = 0x10000; // これより小さい印は gohan の絵の番号、大きい印は名前の番地
bool ready = false;
} // namespace

struct Icons::Job {
    std::shared_ptr<Icons *> owner;
    struct Picture { std::uint32_t key; std::string name; std::unique_ptr<Raw> raw; std::unique_ptr<Sprite> sprite; };
    std::vector<Picture> pictures;
};
bool Icons::Wire() { return ready = VerifyNative(Checks); }
void Icons::Open(std::span<const std::uint8_t> hidden) {
    Close();
    alive_ = std::make_shared<Icons *>(this);
    hidden_ = std::make_unique<items::HiddenIconArchive>();
    if (hidden.empty() || !hidden_->Parse(hidden.data(), hidden.size())) hidden_.reset();
}
void Icons::Close() {
    if (alive_) *alive_ = nullptr;
    alive_.reset();
    std::vector<Slot>().swap(slots_);
    std::vector<std::uint32_t>().swap(wanted_);
    hidden_.reset();
    std::vector<std::uint32_t>().swap(asked_);
    reading_ = full_ = named_ = false;
    ++revision_;
}
std::uint32_t Icons::KeyOf(std::uint32_t item) const {
    const std::uint16_t id = item & 0x7FFF;
    if (id >= FirstItem) {
        if (!ready) return 0;
        alignas(4) const std::uint32_t word = item;
        return reinterpret_cast<std::uint32_t (*)(const std::uint32_t *)>(IconName)(&word);
    }
    const auto *entry = items::SharedNames().Hidden(id);
    return entry && hidden_ && hidden_->Find(entry->icon) ? entry->icon : 0;
}
Icons::Slot *Icons::Get(std::uint32_t key) {
    for (auto &slot : slots_) if (slot.key == key) { slot.used = age_; return &slot; }
    return nullptr;
}
Icons::Slot *Icons::Add(std::uint32_t key) {
    Slot *to = nullptr;
    if (slots_.size() < Limit) { slots_.emplace_back(); to = &slots_.back(); }
    else {
        auto oldest = std::min_element(slots_.begin(), slots_.end(), [](const Slot &a, const Slot &b) { return a.used < b.used; });
        if (oldest->used + 1 >= age_) { full_ = true; return nullptr; } // 全部、今の画面で使っている
        to = &*oldest;
        *to = {};
    }
    to->key = key;
    to->used = age_;
    return to;
}
const Sprite *Icons::Find(std::uint32_t item) {
    const auto key = KeyOf(item);
    if (!key) return nullptr;
    auto *slot = Get(key);
    if (!slot && key < OwnKeys) { // gohan の絵は手元にあるので、その場で用意する
        const auto *pixels = hidden_->Find(std::uint16_t(key));
        if (!pixels || !(slot = Add(key))) return nullptr;
        slot->raw = std::make_unique<Raw>();
        std::memcpy(slot->raw->data(), pixels, IconBytes);
        slot->sprite = std::make_unique<Sprite>();
        DecodeIcon(*slot->raw, *slot->sprite);
    }
    if (!slot) {
        const auto has = [key](const std::vector<std::uint32_t> &list) { return std::find(list.begin(), list.end(), key) != list.end(); };
        if (!full_ && !has(wanted_) && !has(asked_) && wanted_.size() < Limit) wanted_.push_back(key);
        return nullptr;
    }
    return slot->sprite.get();
}
const Icons::Raw *Icons::FindRaw(std::uint32_t item) {
    if (Find(item)) if (auto *slot = Get(KeyOf(item))) return slot->raw.get();
    const auto key = KeyOf(item);
    if (key) { if (auto *slot = Get(key); !slot || !slot->missing) return nullptr; } // 読んでいる途中
    constexpr std::uint32_t LeafItem = 0x7FFF; // 表に無い番号。ゲームは葉の絵を返す
    if (!ready || (item & 0x7FFF) == LeafItem) return nullptr;
    return FindRaw(LeafItem);
}
void Icons::Work(void *context) {
    auto &job = *static_cast<Job *>(context);
    romfs::Session session;
    const auto take = [&](std::size_t from, std::size_t count) {
        std::vector<std::string> names;
        for (std::size_t i = from; i < from + count; ++i) names.push_back(job.pictures[i].name + ".bclim");
        darc::Writer out;
        if (!romfs::TakePictures(session, IconArc, names, 0x2000, out)) return false;
        const auto archive = out.Build();
        for (std::size_t i = from; i < from + count; ++i) {
            darc::Entry e;
            grass::Picture p;
            auto &picture = job.pictures[i];
            if (!darc::Find(archive, (picture.name + ".bclim").c_str(), e) || e.bytes != FileBytes || !grass::Parse(std::span(archive).subspan(e.offset, e.bytes), p) ||
                p.format != grass::Format::Etc1A4 || p.width != IconSide || p.height != IconSide) continue;
            picture.raw = std::make_unique<Raw>();
            std::memcpy(picture.raw->data(), p.data.data(), IconBytes);
            picture.sprite = std::make_unique<Sprite>();
            DecodeIcon(*picture.raw, *picture.sprite);
        }
        return true;
    };
    // 1 つでも無い絵があると全部読めないので、その時は 1 枚ずつ読む。
    if (!take(0, job.pictures.size())) for (std::size_t i = 0; i < job.pictures.size(); ++i) take(i, 1);
}
void Icons::Done(void *context) {
    const std::unique_ptr<Job> job(static_cast<Job *>(context));
    auto *self = *job->owner;
    if (!self) return; // 閉じた
    self->reading_ = false;
    self->asked_.clear();
    bool any = false;
    for (auto &picture : job->pictures) {
        auto *slot = self->Add(picture.key);
        if (!slot) continue;
        slot->raw = std::move(picture.raw);
        slot->sprite = std::move(picture.sprite);
        slot->missing = !slot->sprite;
        any = true;
    }
    if (any) ++self->revision_;
}
void Icons::Discard(void *context) { delete static_cast<Job *>(context); }
void Icons::Step() {
    if (!named_ && items::SharedNames().Settled()) { named_ = true; ++revision_; } // 表を読み終えたら、木や花の絵が引ける
    if (reading_ || wanted_.empty() || !alive_) return;
    auto job = std::unique_ptr<Job>(new (std::nothrow) Job{alive_, {}});
    if (!job) return;
    const auto count = std::min<std::size_t>(wanted_.size(), Batch);
    for (std::size_t i = 0; i < count; ++i) {
        const auto *name = reinterpret_cast<const char *>(std::uintptr_t(wanted_[i]));
        job->pictures.push_back({wanted_[i], memory::Readable(wanted_[i], 16) ? std::string(name, strnlen(name, 24)) : std::string(Leaf), nullptr, nullptr});
    }
    if (!core::jobs::Submit({job.get(), Work, Done, Discard})) return; // 次のフレームでもう一度
    job.release();
    asked_.assign(wanted_.begin(), wanted_.begin() + std::ptrdiff_t(count));
    wanted_.erase(wanted_.begin(), wanted_.begin() + std::ptrdiff_t(count));
    reading_ = true;
}
} // namespace gohan::game::map
