#include "features/backup/store.hpp"
#include "core/files.hpp"
#include <algorithm>
#include <cstdio>

namespace gohan::features::backup {
namespace {
namespace files = core::files;
constexpr const char *Before = "before/";
std::string Folder(const Roots &roots, data::Kind kind) { return roots.own + "/" + data::Info(kind).folder; }
bool Ends(const std::string &name, const char *extension) {
    const std::string tail(extension);
    return name.size() > tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0;
}
// 名前は日時で始まるので、逆順に並べると新しい順になる。
std::vector<std::string> Names(const std::string &folder, const char *extension) {
    std::vector<std::string> names;
    files::List(folder.c_str(), false, names);
    std::erase_if(names, [&](const std::string &name) { return !Ends(name, extension); });
    std::sort(names.rbegin(), names.rend());
    return names;
}
} // namespace

std::string FindCheckpoint(const std::string &saves, std::uint32_t unique) {
    char prefix[16];
    std::snprintf(prefix, sizeof(prefix), "0x%05X", unsigned(unique));
    std::vector<std::string> names;
    files::List(saves.c_str(), true, names);
    std::sort(names.begin(), names.end());
    for (const auto &name : names) if (name.starts_with(prefix)) return saves + "/" + name;
    return {};
}
std::vector<Entry> Scan(const Roots &roots, data::Kind kind) {
    std::vector<Entry> out;
    const auto folder = Folder(roots, kind);
    const auto *extension = data::Info(kind).extension;
    for (auto &name : Names(folder, extension)) out.push_back({std::move(name)});
    for (const auto &name : Names(folder + "/before", extension)) out.push_back({Before + name});
    if (!roots.checkpoint.empty()) {
        std::vector<std::string> names;
        files::List(roots.checkpoint.c_str(), true, names);
        std::sort(names.rbegin(), names.rend());
        for (auto &name : names) {
            Entry entry{std::move(name), true};
            if (FileSource(roots, entry).Valid()) out.push_back(std::move(entry));
        }
    }
    if (out.size() > MaxEntries) out.resize(MaxEntries);
    return out;
}
bool Load(const Roots &roots, data::Kind kind, const Entry &entry, data::Bytes &payload) {
    const auto path = Folder(roots, kind) + "/" + entry.name;
    const auto file = files::ReadAll(path.c_str(), data::Info(kind).bytes + 64);
    return file && data::Unpack(kind, data::Bytes(file.data.get(), file.data.get() + file.size), payload);
}
bool Save(const Roots &roots, data::Kind kind, const std::string &stamp, const data::Bytes &payload, bool before) {
    const auto *extension = data::Info(kind).extension;
    const auto folder = Folder(roots, kind) + (before ? "/before" : "");
    if (!files::MakeFolders(folder.c_str())) return false;
    const auto base = folder + "/" + stamp;
    // 同じ秒に 2 回保存しても、前の物を上書きしない。
    std::string path = base + extension;
    std::uint64_t size = 0;
    const auto taken = [&] { files::ReadParts(path.c_str(), {}, &size); return size != 0; };
    for (unsigned n = 2; taken(); ++n) {
        if (n > 99) return false;
        path = base + "-" + std::to_string(n) + extension;
    }
    if (!files::WriteChecked(path.c_str(), data::Pack(kind, payload))) return false;
    if (!before) return true;
    auto names = Names(folder, extension);
    for (std::size_t i = KeepBefore; i < names.size(); ++i) files::Delete((folder + "/" + names[i]).c_str());
    return true;
}

bool LoadFriends(const Roots &roots, const Entry &entry, std::uint16_t player, std::uint16_t town, data::Bytes &payload) {
    FileSource garden(roots, entry);
    const auto resident = data::FindResident(garden, player, town);
    if (resident >= data::Residents) return false;
    const auto path = roots.checkpoint + "/" + entry.name + "/friend" + std::to_string(resident + 1) + ".dat";
    const auto file = files::ReadAll(path.c_str(), data::FriendBytes);
    if (!file || file.size != data::FriendBytes) return false;
    payload = data::FriendPayload(player, town, {file.data.get(), file.size});
    return true;
}
bool FileSource::Valid() {
    std::uint64_t size = 0;
    files::ReadParts(path_.c_str(), {}, &size);
    return size == data::GardenBytes;
}
bool FileSource::Read(std::uint32_t offset, void *out, std::uint32_t bytes) {
    files::Part part{offset, bytes, out, false};
    std::uint64_t size = 0;
    files::ReadParts(path_.c_str(), {&part, 1}, &size);
    return part.ok && size == data::GardenBytes;
}
} // namespace gohan::features::backup
