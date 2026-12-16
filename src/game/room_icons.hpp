#pragma once
#include "core/files.hpp"
#include <cstdint>

namespace gohan::game {
// 家具リストの絵（SD の common/hhd_icons.bin、64x64 が約 4,400 枚）。画面に見えるマスの分だけを読み、枠へ置く。
// 読むのは裏の作業で、プラグイン側の控えへ。枠（ゲームのヒープ）へ写すのはゲームのスレッドなので、枠はいつでも返せる。
class RoomIcons {
  public:
    static constexpr unsigned Slots = 24; // 同時に見えるのは最大 21。残りは描き終わるのを待つ枠
    static constexpr std::size_t Bytes = 4096;
    using Flush = void (*)(const void *, unsigned);
    enum class State { Idle, Loading, Ready, Failed };
    ~RoomIcons();
    void Request(); // 索引を読む（失敗した後に呼ぶと読み直す）
    State GetState() const { return state_; }
    // 枠の領域（Slots × Bytes）を渡す。nullptr で手放す。
    void SetMemory(void *memory);
    void Want(unsigned slot, std::uint16_t icon); // 0 = 空にする
    const void *Ready(unsigned slot, std::uint16_t icon) const; // 置けていれば絵の場所
    void Poll(Flush flush); // 毎フレーム
  private:
    struct Entry { std::uint16_t id, zero; std::uint32_t offset; };
    struct Batch;
    static core::files::Buffer LoadIndex(const char *path, std::size_t limit);
    const Entry *Find(std::uint16_t icon) const;
    core::files::AsyncLoad load_;
    core::files::Buffer index_;
    State state_ = State::Idle;
    bool started_ = false;
    Batch *batch_ = nullptr; // 読んでいる途中の 1 回分
    std::uint8_t *memory_ = nullptr;
    std::uint16_t want_[Slots]{}, have_[Slots]{};
    std::uint16_t failed_[Slots]{}; // 読めなかった絵。同じ物を毎フレーム読み直さない
};
} // namespace gohan::game
