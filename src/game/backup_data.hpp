#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

// バックアップの対象の、セーブの中の場所と形。ゲームにも SD にも触れない。
// 位置は庭のセーブ（garden_plus.dat と、ゲームが持つ同じ並びのメモリ）の先頭から。
namespace gohan::game::backup {
enum class Kind : unsigned { Photo, Dream, Badge, Design, Designs, Post, Board, Friend };
inline constexpr unsigned Kinds = 8;
inline constexpr std::uint32_t GardenBytes = 0x89B00, FirstResident = 0xA0, ResidentBytes = 0xA480, Residents = 4;
inline constexpr std::uint32_t IdentityAt = 0x55A6, IdentityBytes = 44; // 住人の番号・名前・属性、続けて村の同じ組
inline constexpr std::uint32_t DesignBytes = 0x870, DesignCount = 10, PlainDesignBytes = 0x26C; // 1 面だけの .acnl は 620 バイト
inline constexpr std::uint32_t PostBytes = 0x1AC, PostCount = 15;
// ベストフレンドは庭の外の、住人ごとのファイル（friend1〜4.dat）。中身の前に、持ち主の番号と村の番号を付ける。
inline constexpr std::uint32_t FriendBytes = 0x29608, FriendOwnerBytes = 4;
using Bytes = std::vector<std::uint8_t>;

struct KindInfo {
    const char *folder, *extension;
    std::uint32_t bytes; // 中身の大きさ（見出しを除く）
    bool raw;            // 見出しを付けない（ほかの道具と同じ形）
    bool resident;       // 住人ごとの物
    unsigned choices;    // 選ぶ数。1 なら選ばない
};
const KindInfo &Info(Kind kind);

// 庭のデータの読み手。ゲームのメモリと、バックアップのファイルを同じに扱う。
class Source {
  public:
    virtual bool Read(std::uint32_t offset, void *out, std::uint32_t bytes) = 0;
  protected:
    ~Source() = default;
};
struct Edit { std::uint32_t offset = 0; std::span<const std::uint8_t> data; };

// index は、デザインは画面の並び（0〜9）、掲示板は記事の番号（0〜14）。ほかでは使わない。
bool Extract(Source &source, Kind kind, unsigned resident, unsigned index, Bytes &out);
// 今の中身が空か（写真が無い・夢番地が無い・使っていない記事）。読めなければ false。
bool Blank(Source &source, Kind kind, unsigned resident, unsigned index);
// 中身が、その種類として使える形か。短い写真と 1 面だけのデザインは、決まった大きさへ広げる。
bool Normalize(Kind kind, Bytes &payload);
// 書く所を出す。payload は Normalize を通った物。edits は payload と scratch を指す。
bool Plan(Source &source, Kind kind, unsigned resident, unsigned index, const Bytes &payload,
          std::array<std::uint8_t, 4> &scratch, std::vector<Edit> &edits);
// ファイル名に足す字（UTF-8）。デザインは題、住人の物は住人の名前。ほかは空。
std::string FileLabel(Source &source, Kind kind, unsigned resident, const Bytes &payload);

// 見出しのある種類のファイル。raw の種類はそのまま。
Bytes Pack(Kind kind, const Bytes &payload);
bool Unpack(Kind kind, Bytes file, Bytes &payload); // file は渡して手放す（大きい物を 2 つ持たない）

// 一覧に出す名前（UTF-8）。居ない住人・空の記事は false。
bool ResidentName(Source &source, unsigned resident, std::string &out);
// 庭のデータの中で、番号と村の番号が合う住人。居なければ Residents。
unsigned FindResident(Source &source, std::uint16_t player, std::uint16_t town);
Bytes FriendPayload(std::uint16_t player, std::uint16_t town, std::span<const std::uint8_t> file);
bool FriendOwned(const Bytes &payload, std::uint16_t player, std::uint16_t town);
bool ChoiceName(Source &source, Kind kind, unsigned resident, unsigned index, std::string &out);
} // namespace gohan::game::backup
