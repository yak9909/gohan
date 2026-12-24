#pragma once
#include "core/files.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace gohan::game::romfs {
struct Reader {
    void *context;
    std::uint64_t size;
    bool (*read)(void *, std::uint64_t, void *, std::size_t);
    bool Read(std::uint64_t offset, void *out, std::size_t bytes) const;
};
// 近い所を続けて読む時に、64 KiB ずつまとめて読む。小さい読み取りは 1 回ごとに 1 ミリ秒ほどかかる。
class Window {
  public:
    static constexpr std::size_t Bytes = 0x10000;
    explicit Window(const Reader &reader) : reader_(reader) {}
    bool Read(std::uint64_t offset, void *out, std::size_t bytes) {
        if (bytes > Bytes) return reader_.Read(offset, out, bytes);
        if (offset < at_ || offset + bytes > at_ + data_.size()) {
            if (offset > reader_.size || bytes > reader_.size - offset) return false;
            data_.resize(std::size_t(std::min<std::uint64_t>(Bytes, reader_.size - offset)));
            at_ = offset;
            if (!reader_.Read(offset, data_.data(), data_.size())) { data_.clear(); return false; }
        }
        if (bytes) std::memcpy(out, data_.data() + std::size_t(offset - at_), bytes);
        return true;
    }
  private:
    Reader reader_;
    std::uint64_t at_ = 0;
    std::vector<std::uint8_t> data_;
};
struct Region { std::uint64_t offset = 0, size = 0; };
// 消費側が返す形式の失敗も、更新→基本の再試行の結果に残す。
enum class Failure { None, Open, Read, Romfs, Missing, Darc, Clim };
struct Attempt { Failure failure = Failure::Open; std::uint32_t result = 0; bool attempted = false; };
struct Status { Attempt update{}, base{}; bool ready = false, fromUpdate = false; };
bool Fits(std::uint64_t offset, std::uint64_t size, std::uint64_t capacity);
class Index {
  public:
    Failure Open(Reader reader); // 見出しはここで一度だけ読む。
    Failure Find(const char *path, Region &out) const;
    // 名前が suffix で終わるファイルを全部渡す。表を丸ごと読む（基本は約 1 MB）。1 つずつ探すより、数十個からはこちらが速い。英数字でない名前と長すぎるパスは飛ばす。
    using Listed = void (*)(void *context, const char *path, std::uint64_t bytes);
    Failure List(const char *suffix, Listed visit, void *context) const;
  private:
    Reader reader_{};
    std::uint64_t level_ = 0;
    std::uint32_t header_[10]{};
    bool ready_ = false;
};
using Consumer = Failure (*)(const Reader &, void *);
// ハンドルと見出しを保持。開く→大きさ→同じ Reader で読む。更新が無い／読めない時は基本へ。
class Session {
  public:
    Session();
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    Status Visit(const char *path, Consumer consumer, void *context);
    // 更新・基本の片方の一覧。PC では開けない。
    Failure List(bool update, const char *suffix, Index::Listed visit, void *context);
    void Close();
  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
core::files::Buffer ReadAll(const char *path, std::size_t limit);
} // namespace gohan::game::romfs
