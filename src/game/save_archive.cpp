#include "game/save_archive.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

namespace gohan::game::save_archive {
namespace {
using CTRPluginFramework::File;
constexpr std::uint32_t Chunk = 0x8000;
constexpr std::uint64_t Spare = 0x100000, MaxFile = 0x1000000;
struct Item { std::u16string name; std::string path; std::uint64_t size; };
struct Archive {
    FS_Archive handle = 0;
    bool open = false;
    bool Open(FS_ArchiveID id) { return open = R_SUCCEEDED(FSUSER_OpenArchive(&handle, id, fsMakePath(PATH_EMPTY, ""))); }
    ~Archive() { if (open) FSUSER_CloseArchive(handle); }
};
struct Stream {
    Handle handle = 0;
    ~Stream() { if (handle) FSFILE_Close(handle); }
};
End List(FS_Archive archive, std::vector<Item> &items) {
    Handle dir = 0;
    if (R_FAILED(FSUSER_OpenDirectory(&dir, archive, fsMakePath(PATH_ASCII, "/")))) return End::Open;
    End end = End::Ok;
    for (;;) {
        FS_DirectoryEntry entry{};
        u32 count = 0;
        if (R_FAILED(FSDIR_Read(dir, &count, 1, &entry))) { end = End::Read; break; }
        if (!count) break;
        // 知っている形（一番上にファイルだけ、名前は英数字）と違えば、一部だけを写さずにやめる。
        Item item{u"/", {}, entry.fileSize};
        bool plain = !(entry.attributes & FS_ATTRIBUTE_DIRECTORY) && entry.fileSize <= MaxFile && items.size() < 32;
        for (unsigned i = 0; i < std::size(entry.name) && entry.name[i]; ++i) {
            const auto c = entry.name[i];
            plain = plain && c > 0x20 && c < 0x7F && c != '/' && c != '\\';
            item.name += char16_t(c);
            item.path += char(c);
        }
        if (!plain || item.path.empty()) { end = End::Strange; break; }
        items.push_back(std::move(item));
    }
    FSDIR_Close(dir);
    return end == End::Ok && items.empty() ? End::Strange : end;
}
End Copy(FS_Archive archive, const Item &item, const std::string &target, std::uint8_t *buffer, std::uint8_t *check, core::Signal &stop) {
    Stream in;
    const FS_Path path{PATH_UTF16, u32((item.name.size() + 1) * 2), item.name.c_str()};
    if (R_FAILED(FSUSER_OpenFile(&in.handle, archive, path, FS_OPEN_READ, 0))) return End::Read;
    File out;
    if (File::Open(out, target, File::RWC | File::TRUNCATE)) return End::Write;
    End end = End::Ok;
    // 1 回目で書き、2 回目で SD を読み直して、元と比べる。
    for (unsigned pass = 0; pass < 2 && end == End::Ok; ++pass) {
        if (out.Seek(0, File::SET)) end = End::Write;
        for (std::uint64_t at = 0; at < item.size && end == End::Ok;) {
            const u32 want = u32(std::min<std::uint64_t>(Chunk, item.size - at));
            u32 got = 0;
            if (stop.Get()) end = End::Interrupted;
            else if (R_FAILED(FSFILE_Read(in.handle, &got, at, buffer, want)) || got != want) end = End::Read;
            else if (!pass ? out.Write(buffer, want) != 0 : out.Read(check, want) != 0 || std::memcmp(buffer, check, want)) end = End::Write;
            at += want;
        }
        if (!pass && end == End::Ok && out.Flush()) end = End::Write;
    }
    if (end == End::Ok && out.GetSize() != item.size) end = End::Write;
    out.Close();
    return end;
}
} // namespace
std::uint32_t UniqueId() { return std::uint32_t(CTRPluginFramework::Process::GetTitleID() >> 8) & 0xFFFFF; }
End CopyAll(const std::string &folder, core::Signal &stop) {
    Archive save, card;
    if (!save.Open(ARCHIVE_SAVEDATA) || !card.Open(ARCHIVE_SDMC)) return End::Open;
    std::vector<Item> items;
    if (const auto end = List(save.handle, items); end != End::Ok) return end;
    u64 total = Spare, space = 0;
    for (const auto &item : items) total += item.size;
    if (R_FAILED(FSUSER_GetFreeBytes(&space, card.handle))) return End::Open;
    if (space < total) return End::NoSpace;
    std::unique_ptr<std::uint8_t[]> buffer(new (std::nothrow) std::uint8_t[Chunk * 2]);
    if (!buffer) return End::Read;
    for (const auto &item : items)
        if (const auto end = Copy(save.handle, item, folder + "/" + item.path, buffer.get(), buffer.get() + Chunk, stop); end != End::Ok) return end;
    return stop.Get() ? End::Interrupted : End::Ok;
}
} // namespace gohan::game::save_archive
