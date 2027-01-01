#include "features/backup/store.hpp"
#include "core/files.hpp"
#include <algorithm>
#include <cstdio>

namespace gohan::features::backup {
namespace {
namespace files = core::files;
constexpr const char *Before = "before/";
constexpr std::size_t Digits = 6; // 控えの通し番号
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
// 名前に使えない字を替える。UTF-8 の字の途中では切らない。
std::string Clean(const std::string &label) {
    std::string out;
    for (const char c : label) {
        if (out.size() >= 60 && (c & 0xC0) != 0x80) break;
        out += static_cast<unsigned char>(c) < 0x20 || std::string_view("\\/:*?\"<>|").find(c) != std::string_view::npos ? '_' : c;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    return out;
}
unsigned Number(const std::string &name) {
    unsigned value = 0;
    for (std::size_t i = 0; i < Digits; ++i) {
        if (i >= name.size() || name[i] < '0' || name[i] > '9') return 0;
        value = value * 10 + unsigned(name[i] - '0');
    }
    return value;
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
std::vector<Entry> Scan(const Roots &roots, data::Kind kind, const core::Signal &leaving) {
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
            if (leaving.Get()) return {};
            Entry entry{std::move(name), true};
            if (FileSource(roots, entry).Valid()) out.push_back(std::move(entry));
        }
    }
    if (out.size() > MaxEntries) out.resize(MaxEntries);
    return out;
}
bool Load(const Roots &roots, data::Kind kind, const Entry &entry, data::Bytes &payload) {
    const auto path = Folder(roots, kind) + "/" + entry.name;
    auto file = files::ReadAll(path.c_str(), data::Info(kind).bytes + 64);
    if (!file) return false;
    data::Bytes bytes(file.data.get(), file.data.get() + file.size);
    file = {};
    return data::Unpack(kind, std::move(bytes), payload);
}
bool Save(const Roots &roots, data::Kind kind, const std::string &stamp, const std::string &label, data::Bytes payload, bool before) {
    const auto *extension = data::Info(kind).extension;
    const auto folder = Folder(roots, kind) + (before ? "/before" : "");
    if (!files::MakeFolders(folder.c_str())) return false;
    std::vector<std::string> names; // 番号のある控え。番号の新しい順
    if (before) {
        names = Names(folder, extension);
        std::erase_if(names, [](const std::string &name) { return !Number(name); });
        std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return Number(a) > Number(b); });
    }
    char number[16] = "";
    if (before) std::snprintf(number, sizeof(number), "%0*u ", int(Digits), (names.empty() ? 0u : Number(names.front())) + 1);
    const auto tail = Clean(label);
    const auto base = folder + "/" + number + stamp + (tail.empty() ? "" : " " + tail);
    // 同じ秒に 2 回保存しても、前の物を上書きしない。
    std::string path = base + extension;
    std::uint64_t size = 0;
    const auto taken = [&] { files::ReadParts(path.c_str(), {}, &size); return size != 0; };
    for (unsigned n = 2; taken(); ++n) {
        if (n > 99) return false;
        path = base + "-" + std::to_string(n) + extension;
    }
    const auto file = data::Pack(kind, payload);
    data::Bytes().swap(payload);
    if (!files::WriteChecked(path.c_str(), file)) return false;
    // names は書く前の一覧なので、今の控えは入っていない。
    for (std::size_t i = KeepBefore - 1; i < names.size(); ++i) files::Delete((folder + "/" + names[i]).c_str());
    return true;
}

std::string DisplayName(const Entry &entry) {
    if (entry.checkpoint) return "Checkpoint: " + entry.name;
    const auto name = entry.name.substr(0, entry.name.rfind('.'));
    if (!name.starts_with(Before)) return name;
    const auto rest = name.substr(std::string_view(Before).size());
    return "復元前: " + (Number(rest) ? rest.substr(std::min(Digits + 1, rest.size())) : rest);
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
