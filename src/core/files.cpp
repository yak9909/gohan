#include "core/files.hpp"
#include "core/checked_write.hpp"
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#ifdef __3DS__
#include <CTRPluginFramework.hpp>
#else
#include <filesystem>
#include <fstream>
#endif

namespace gohan::core::files {
Buffer ReadAll(const char *path, std::size_t limit) {
    if (!path) return {};
#ifdef __3DS__
    CTRPluginFramework::File file;
    if (CTRPluginFramework::File::Open(file, path, CTRPluginFramework::File::READ)) return {};
    const auto size = file.GetSize();
#else
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return {};
    const auto end = file.tellg();
    if (end < 0) return {};
    const auto size = static_cast<std::uint64_t>(end);
#endif
    Buffer result;
    if (size && size <= limit && size < std::numeric_limits<std::size_t>::max()) {
        result.data.reset(new (std::nothrow) std::uint8_t[static_cast<std::size_t>(size) + 1]);
        if (result.data) {
#ifdef __3DS__
            const bool read = file.Read(result.data.get(), static_cast<std::uint32_t>(size)) == 0;
#else
            file.seekg(0);
            const bool read = bool(file.read(reinterpret_cast<char *>(result.data.get()), static_cast<std::streamsize>(size)));
#endif
            if (read) { result.size = static_cast<std::size_t>(size); result.data[result.size] = 0; }
            else result = {};
        }
    }
#ifdef __3DS__
    file.Close();
#endif
    return result;
}
void ReadParts(const char *path, std::span<Part> parts, std::uint64_t *size) {
    if (size) *size = 0;
    for (auto &part : parts) part.ok = false;
    if (!path) return;
#ifdef __3DS__
    using CTRPluginFramework::File;
    File file;
    if (File::Open(file, path, File::READ)) return;
    const std::uint64_t total = file.GetSize();
#else
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return;
    const auto total = static_cast<std::uint64_t>(file.tellg());
#endif
    if (size) *size = total;
    for (auto &part : parts) {
        if (!part.target || std::uint64_t(part.offset) + part.bytes > total) continue;
#ifdef __3DS__
        part.ok = file.Seek(part.offset, File::SET) == 0 && file.Read(part.target, part.bytes) == 0;
#else
        file.clear();
        file.seekg(part.offset);
        part.ok = bool(file.read(static_cast<char *>(part.target), part.bytes));
#endif
    }
#ifdef __3DS__
    file.Close();
#endif
}
namespace {
struct DiskFiles {
#ifdef __3DS__
    using File = CTRPluginFramework::File;
    bool Exists(const char *path) { return File::Exists(path) == 1; }
    bool Rename(const char *from, const char *to) { return File::Rename(from, to) == 0; }
    bool Remove(const char *path) { return File::Remove(path) == 0; }
    bool Write(const char *path, std::span<const std::uint8_t> data) {
        File file;
        if (File::Open(file, path, File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC)) return false;
        const bool ok = file.Write(data.data(), std::uint32_t(data.size())) == 0 && file.Flush() == 0;
        file.Close();
        return ok;
    }
#else
    bool Exists(const char *path) { return bool(std::ifstream(path, std::ios::binary)); }
    bool Rename(const char *from, const char *to) { return std::rename(from, to) == 0; }
    bool Remove(const char *path) { return std::remove(path) == 0; }
    bool Write(const char *path, std::span<const std::uint8_t> data) {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        return bool(file.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size())).flush());
    }
#endif
    bool Same(const char *path, std::span<const std::uint8_t> data) {
        const auto read = ReadAll(path, data.size());
        return read && read.size == data.size() && std::memcmp(read.data.get(), data.data(), data.size()) == 0;
    }
};
} // namespace
bool List(const char *folder, bool folders, std::vector<std::string> &names) {
    names.clear();
#ifdef __3DS__
    using CTRPluginFramework::Directory;
    Directory dir;
    if (Directory::Open(dir, folder) != 0) return false;
    if (folders) dir.ListDirectories(names);
    else dir.ListFiles(names);
    dir.Close();
#else
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(folder, error))
        if (entry.is_directory() == folders) names.push_back(reinterpret_cast<const char *>(entry.path().filename().u8string().c_str()));
    if (error) return false;
#endif
    return true;
}
bool MakeFolders(const char *path) {
#ifdef __3DS__
    using CTRPluginFramework::Directory;
    std::string part(path);
    for (std::size_t at = part.find('/', 1); ; at = part.find('/', at + 1)) {
        Directory::Create(part.substr(0, at)); // あれば失敗するだけ
        if (at == std::string::npos) break;
    }
    return Directory::IsExists(path) == 1;
#else
    std::error_code error;
    std::filesystem::create_directories(path, error);
    return std::filesystem::is_directory(path, error);
#endif
}
bool Delete(const char *path) { return path && DiskFiles{}.Remove(path); }
bool MoveFolder(const char *from, const char *to) {
#ifdef __3DS__
    using CTRPluginFramework::Directory;
    return Directory::IsExists(to) == 0 && Directory::Rename(from, to) == 0;
#else
    std::error_code error;
    if (std::filesystem::exists(to, error)) return false;
    std::filesystem::rename(from, to, error);
    return !error;
#endif
}
bool RemoveFolder(const char *path) {
#ifdef __3DS__
    return CTRPluginFramework::Directory::Remove(path) == 0;
#else
    std::error_code error;
    return std::filesystem::remove_all(path, error) > 0 && !error;
#endif
}
bool WriteChecked(const char *path, std::span<const std::uint8_t> data) {
    if (!path || data.empty()) return false;
#ifdef __3DS__
    char folder[256];
    if (std::strlen(path) >= sizeof(folder)) return false;
    std::strcpy(folder, path);
    for (char *slash = std::strchr(folder + 1, '/'); slash; slash = std::strchr(slash + 1, '/')) {
        *slash = 0;
        CTRPluginFramework::Directory::Create(folder); // あれば失敗するだけ
        *slash = '/';
    }
#endif
    DiskFiles files;
    return CheckedWrite(path, data, files);
}
Buffer ReadChecked(const char *path, std::size_t limit) {
    DiskFiles files;
    if (!path || !RecoverPrevious(path, files)) return {};
    return ReadAll(path, limit);
}
bool CommonPath(char *out, std::size_t capacity, const char *name) {
    if (!out || !capacity || !name) return false;
    const auto n = std::snprintf(out, capacity, "/luma/plugins/gohan/common/%s", name);
    return n >= 0 && static_cast<std::size_t>(n) < capacity;
}
bool TitlePath(char *out, std::size_t capacity, std::uint64_t title, const char *name) {
    if (!out || !capacity || !name) return false;
    const auto n = std::snprintf(out, capacity, "/luma/plugins/gohan/%016llX/%s", static_cast<unsigned long long>(title), name);
    return n >= 0 && static_cast<std::size_t>(n) < capacity;
}
bool TitlePath(char *out, std::size_t capacity, const char *name) {
#ifdef __3DS__
    return TitlePath(out, capacity, CTRPluginFramework::Process::GetTitleID(), name);
#else
    return TitlePath(out, capacity, 0, name);
#endif
}
struct AsyncLoad::Context {
    AsyncLoad *owner;
    char path[256];
    std::size_t limit;
    Loader loader;
    Buffer result;
    static void Work(void *p) { auto &c = *static_cast<Context *>(p); c.result = c.loader(c.path, c.limit); }
    static void Done(void *p) {
        auto &c = *static_cast<Context *>(p);
        if (c.owner) {
            c.owner->result_ = std::move(c.result);
            c.owner->state_ = State::Ready;
            c.owner->context_ = nullptr;
        }
        delete &c;
    }
};
AsyncLoad::~AsyncLoad() {
    // 作業は owner に触れない。完了と破棄はゲーム側なので、ここで切り離せる。
    if (context_) context_->owner = nullptr;
}
bool AsyncLoad::Start(const char *path, std::size_t limit, Loader loader, jobs::Queue &queue) {
    if (!path || !loader || std::strlen(path) >= sizeof(Context::path) || GetState() != State::Empty) return false;
    auto *c = new (std::nothrow) Context{this, {}, limit, loader, {}};
    if (!c) return false;
    std::strcpy(c->path, path);
    if (!queue.Submit({c, Context::Work, Context::Done, Context::Done})) { delete c; return false; }
    context_ = c;
    state_ = State::Reading;
    return true;
}
AsyncLoad::State AsyncLoad::GetState() const { return state_; }
bool AsyncLoad::Take(Buffer &out) {
    if (GetState() != State::Ready) return false;
    out = std::move(result_);
    state_ = State::Empty;
    return true;
}
} // namespace gohan::core::files
