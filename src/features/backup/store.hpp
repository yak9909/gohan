#pragma once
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
std::vector<Entry> Scan(const Roots &roots, data::Kind kind);
bool Load(const Roots &roots, data::Kind kind, const Entry &entry, data::Bytes &payload); // gohan の保存から
// 保存する。before なら復元の前の控えで、古い物は 5 つを残して消す。
bool Save(const Roots &roots, data::Kind kind, const std::string &stamp, const data::Bytes &payload, bool before);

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
