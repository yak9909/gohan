#pragma once
#include "core/signal.hpp"
#include "game/backup_data.hpp"
#include <string>
#include <vector>

// バックアップの SD の側。作業のスレッドから呼ぶ。ゲームには触れない。
namespace gohan::features::backup {
namespace data = game::backup;
struct Roots {
    std::string own;        // gohan の backup フォルダ
    std::string checkpoint; // Checkpoint の、このゲームのフォルダ。無ければ空
};
struct Entry {
    std::string name;
    bool checkpoint = false; // Checkpoint の全体のバックアップ。読むだけ
};
inline constexpr std::size_t KeepBefore = 5, MaxEntries = 400;

// Checkpoint の saves フォルダから、このゲームの物（「0x」と番号で始まる）を探す。
std::string FindCheckpoint(const std::string &saves, std::uint32_t unique);
// 新しい順。gohan の保存、復元の前の控え、Checkpoint の順に並べる。
std::vector<Entry> Scan(const Roots &roots, data::Kind kind, const core::Signal &leaving); // leaving が立ったら、途中でやめる
bool Load(const Roots &roots, data::Kind kind, const Entry &entry, data::Bytes &payload); // gohan の保存から
// 保存する。名前は日時と label。before なら復元の前の控えで、頭に通し番号を付け、番号の新しい 5 つを残す
// （本体の時計を戻していても、今の控えを消さない）。番号の無い名前は、利用者が残した物とみなして消さない。
bool Save(const Roots &roots, data::Kind kind, const std::string &stamp, const std::string &label, data::Bytes payload, bool before);
std::string DisplayName(const Entry &entry); // 一覧の行

// Checkpoint の中の、庭のセーブの読み手。
class FileSource final : public data::Source {
  public:
    FileSource(const Roots &roots, const Entry &entry) : path_(roots.checkpoint + "/" + entry.name + "/garden_plus.dat") {}
    bool Valid();
    bool Read(std::uint32_t offset, void *out, std::uint32_t bytes) override;
  private:
    std::string path_;
};
// 同じ番号の住人の、ベストフレンドのファイルを取り出す。
bool LoadFriends(const Roots &roots, const Entry &entry, std::uint16_t player, std::uint16_t town, data::Bytes &payload);
} // namespace gohan::features::backup
