#pragma once
#include "core/files.hpp"

namespace gohan::game {
// SD の common/ にある資源 1 つ。頼まれたら裏で読み、使い終わるまで持つ。ゲームのスレッドから。
class SdFile {
  public:
    enum class State { Idle, Loading, Ready, Failed };
    SdFile(const char *name, std::size_t limit) : name_(name), limit_(limit) {}
    void Request();         // 読んでいなければ読み始める（失敗した後に呼ぶと読み直す）
    void Want(const char *name); // 別のファイルに替えて頼む。読んでいる途中の物は、届いたら捨てる
    void Drop();            // 中身を返す。読んでいる途中なら、届いたら捨てる
    void Poll();            // 毎フレーム
    State GetState() const { return state_; }
    const core::files::Buffer &Data() const { return data_; }
    core::files::Buffer Take(); // 中身を渡して Idle へ戻る
    const char *Name() const { return name_; }
  private:
    const char *name_;
    std::size_t limit_;
    core::files::AsyncLoad load_;
    core::files::Buffer data_;
    State state_ = State::Idle;
    bool started_ = false, stale_ = false;
};
} // namespace gohan::game
