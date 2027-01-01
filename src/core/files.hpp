#pragma once
#include "core/jobs.hpp"
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace gohan::core::files {
struct Buffer {
    std::unique_ptr<std::uint8_t[]> data;
    std::size_t size = 0;
    explicit operator bool() const { return data != nullptr; }
};
// 成功時は size の直後に 1 B のゼロを付ける。空ファイル・上限超過・読み取り失敗は空を返す。
Buffer ReadAll(const char *path, std::size_t limit);
// 大きなファイルの一部ずつを読む。結果は部分ごとの ok。size にはファイルの大きさを返す（開けなければ 0）。
struct Part {
    std::uint32_t offset = 0, bytes = 0;
    void *target = nullptr;
    bool ok = false;
};
// 前の中身を失わない書き方（checked_write.hpp）。無いフォルダは作る。
bool WriteChecked(const char *path, std::span<const std::uint8_t> data);
Buffer ReadChecked(const char *path, std::size_t limit); // WriteChecked が途中で止まっていたら、前の中身を読む
void ReadParts(const char *path, std::span<Part> parts, std::uint64_t *size = nullptr);
// フォルダの中の名前。folders なら下のフォルダ、違えばファイルだけ。開けなければ false。作業のスレッドから。
bool List(const char *folder, bool folders, std::vector<std::string> &names);
bool MakeFolders(const char *path); // 途中のフォルダも作る。あれば成功
bool Delete(const char *path);      // ファイル 1 つ
bool MoveFolder(const char *from, const char *to); // 同じ SD の中。先があれば失敗
bool RemoveFolder(const char *path); // 中身ごと。自分が作った途中の物だけに使う
bool CommonPath(char *out, std::size_t capacity, const char *name);
bool TitlePath(char *out, std::size_t capacity, std::uint64_t title, const char *name);
bool TitlePath(char *out, std::size_t capacity, const char *name);
class AsyncLoad {
  public:
    enum class State { Empty, Reading, Ready };
    using Loader = Buffer (*)(const char *, std::size_t);
    AsyncLoad() = default;
    ~AsyncLoad();
    AsyncLoad(const AsyncLoad &) = delete;
    AsyncLoad &operator=(const AsyncLoad &) = delete;
    // 呼び出しと照会はゲームのスレッドだけ。破棄しても、受理済みの I/O の文脈は作業が保持する。
    bool Start(const char *path, std::size_t limit, Loader loader = ReadAll, jobs::Queue &queue = jobs::Global());
    State GetState() const;
    bool Take(Buffer &out); // 失敗した読み込みも Ready になり、空を返して Empty へ戻る。
  private:
    struct Context;
    Context *context_ = nullptr;
    State state_ = State::Empty;
    Buffer result_;
};
} // namespace gohan::core::files
