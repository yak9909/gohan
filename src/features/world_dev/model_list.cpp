#include "features/world_dev/model_list.hpp"
#ifdef GOHAN_DEV
#include <cstring>
#include <new>

namespace gohan::features::world_dev {
std::uint32_t ModelList::Bytes(unsigned i) const {
    auto bytes = entries_[i].bytes;
    for (unsigned n = 0; n < count_; ++n)
        if (entries_[n].bytes > bytes && !std::strcmp(Path(n), Path(i))) bytes = entries_[n].bytes;
    return bytes;
}
bool ModelList::Build(game::romfs::Failure &failure) {
    using game::romfs::Failure;
    // 1 周目で数え、2 周目で写す（伸ばしながら写すと、途中で倍の領域が要る）。
    struct Pass { ModelList *list; std::uint32_t text = 0; unsigned count = 0; bool store = false; };
    const auto visit = [](void *context, const char *path, std::uint64_t bytes) {
        auto &pass = *static_cast<Pass *>(context);
        const auto length = static_cast<std::uint32_t>(std::strlen(path)) + 1;
        if (pass.store) {
            std::memcpy(pass.list->text_.get() + pass.text, path, length);
            pass.list->entries_[pass.count] = {pass.text, bytes > 0xFFFFFFFFu ? 0xFFFFFFFFu : std::uint32_t(bytes)};
        }
        pass.text += length;
        ++pass.count;
    };
    game::romfs::Session romfs;
    Pass measure{this};
    failure = romfs.List(false, ".bcres", visit, &measure);
    if (failure != Failure::None) return false;
    base_ = measure.count;
    // 更新は無くてもよい。途中で失敗したら、基本の分だけにする。
    Pass both = measure;
    const bool updated = romfs.List(true, ".bcres", visit, &both) == Failure::None;
    if (updated) measure = both;
    text_.reset(new (std::nothrow) char[measure.text]);
    entries_.reset(new (std::nothrow) Entry[measure.count]);
    if (!text_ || !entries_) { failure = Failure::Read; return false; }
    Pass store{this, 0, 0, true};
    failure = romfs.List(false, ".bcres", visit, &store);
    if (failure == Failure::None && updated) failure = romfs.List(true, ".bcres", visit, &store);
    if (failure != Failure::None || store.count != measure.count) return false;
    count_ = store.count;
    return count_ != 0;
}
} // namespace gohan::features::world_dev
#endif
