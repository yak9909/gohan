#include "game/romfs_pictures.hpp"
#include <algorithm>

namespace gohan::game::romfs {
namespace {
struct Take { // 1 つの資源から、欲しい名前の絵を全部写す
    const std::vector<std::string> *wanted;
    std::uint32_t limit;
    darc::Writer *out;
};
Failure Copy(const Reader &r, void *context) {
    auto &take = *static_cast<Take *>(context);
    std::uint8_t head[28];
    if (!r.Read(0, head, sizeof(head))) return Failure::Read;
    const auto at = darc::Table(head, r.size);
    if (!at.bytes) return Failure::Darc;
    std::vector<std::uint8_t> table(at.bytes);
    if (!r.Read(at.offset, table.data(), table.size())) return Failure::Read;
    struct Found { darc::Entry entry; const std::string *name; };
    std::vector<Found> found;
    for (const auto &name : *take.wanted) {
        darc::Entry e;
        if (!darc::Find(table, name, r.size, e) || e.bytes > take.limit) return Failure::Darc;
        found.push_back({e, &name});
    }
    // 資源の中の順に読むと、まとめて読める。
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.entry.offset < b.entry.offset; });
    std::vector<std::vector<std::uint8_t>> pictures;
    Window window(r);
    for (const auto &f : found) {
        pictures.emplace_back(f.entry.bytes);
        if (!window.Read(f.entry.offset, pictures.back().data(), pictures.back().size())) return Failure::Read;
    }
    for (std::size_t i = 0; i < found.size(); ++i) take.out->Add(*found[i].name, std::move(pictures[i])); // 全部読めた時だけ足す
    return Failure::None;
}
} // namespace
bool TakePictures(Session &session, const char *arc, const std::vector<std::string> &names, std::uint32_t limit, darc::Writer &out) {
    Take take{&names, limit, &out};
    return session.Visit(arc, Copy, &take).ready;
}
} // namespace gohan::game::romfs
