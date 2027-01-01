#include "game/save_archive.hpp"
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

namespace gohan::game::save_archive {
namespace {
using CTRPluginFramework::File;
constexpr std::uint32_t Chunk = 0x8000, ChunksPerStep = 4;
constexpr std::uint64_t Spare = 0x100000, MaxFile = 0x1000000;
struct Item { std::u16string name; std::string path; std::uint64_t size; };
struct Archive {
    FS_Archive handle = 0;
    bool open = false;
    bool Open(FS_ArchiveID id) { return open = R_SUCCEEDED(FSUSER_OpenArchive(&handle, id, fsMakePath(PATH_EMPTY, ""))); }
    ~Archive() { if (open) FSUSER_CloseArchive(handle); }
};
struct Copy {
    Archive save;
    std::string folder;
    std::vector<Item> items;
    std::size_t index = 0;
    std::uint64_t at = 0;
    bool checking = false; // 1 回目で書き、2 回目で SD を読み直して、元と比べる
    Handle in = 0;
    File out;
    std::uint8_t buffer[Chunk], check[Chunk];
    void CloseFile() {
        if (!in) return;
        FSFILE_Close(in);
        in = 0;
        out.Close();
    }
    ~Copy() { CloseFile(); }
};
std::unique_ptr<Copy> copy; // 作業のスレッドだけが触る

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
End OpenItem(Copy &c, const Item &item) {
    const FS_Path path{PATH_UTF16, u32((item.name.size() + 1) * 2), item.name.c_str()};
    Handle in = 0;
    if (R_FAILED(FSUSER_OpenFile(&in, c.save.handle, path, FS_OPEN_READ, 0))) return End::Read;
    if (File::Open(c.out, c.folder + "/" + item.path, File::RWC | File::TRUNCATE)) {
        FSFILE_Close(in);
        return End::Write;
    }
    c.in = in;
    c.at = 0;
    c.checking = false;
    return End::Busy;
}
End Advance(Copy &c) {
    if (c.index == c.items.size()) return End::Ok;
    const auto &item = c.items[c.index];
    if (!c.in) return OpenItem(c, item);
    if (c.at < item.size) {
        const u32 want = u32(std::min<std::uint64_t>(Chunk, item.size - c.at));
        u32 got = 0;
        if (R_FAILED(FSFILE_Read(c.in, &got, c.at, c.buffer, want)) || got != want) return End::Read;
        if (!c.checking ? c.out.Write(c.buffer, want) != 0 : c.out.Read(c.check, want) != 0 || std::memcmp(c.buffer, c.check, want)) return End::Write;
        c.at += want;
        return End::Busy;
    }
    if (!c.checking) {
        if (c.out.Flush() || c.out.GetSize() != item.size || c.out.Seek(0, File::SET)) return End::Write;
        c.checking = true;
        c.at = 0;
        return End::Busy;
    }
    c.CloseFile();
    ++c.index;
    return End::Busy;
}
End Finish(End end) { if (end != End::Busy) copy.reset(); return end; }
} // namespace
std::uint32_t UniqueId() { return std::uint32_t(CTRPluginFramework::Process::GetTitleID() >> 8) & 0xFFFFF; }
End Begin(const std::string &folder) {
    copy.reset(new (std::nothrow) Copy);
    if (!copy) return End::Read;
    copy->folder = folder;
    Archive card;
    if (!copy->save.Open(ARCHIVE_SAVEDATA) || !card.Open(ARCHIVE_SDMC)) return Finish(End::Open);
    if (const auto end = List(copy->save.handle, copy->items); end != End::Ok) return Finish(end);
    u64 total = Spare, space = 0;
    for (const auto &item : copy->items) total += item.size;
    if (R_FAILED(FSUSER_GetFreeBytes(&space, card.handle))) return Finish(End::Open);
    return Finish(space < total ? End::NoSpace : End::Busy);
}
void Close() { copy.reset(); }
End Step(core::Signal &stop) {
    if (!copy) return End::Open;
    for (unsigned i = 0; i < ChunksPerStep; ++i) {
        if (stop.Get()) return Finish(End::Interrupted);
        if (const auto end = Advance(*copy); end != End::Busy) return Finish(end);
    }
    return End::Busy;
}
} // namespace gohan::game::save_archive
