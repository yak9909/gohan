#include "features/backup/store.hpp"
#include "core/files.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
using namespace gohan::features::backup;
using data::Kind;
namespace fs = std::filesystem;
gohan::core::Signal leaving;
int main() {
    const auto root = fs::temp_directory_path() / "gohan_backup_store_test";
    fs::remove_all(root);
    const auto saves = (root / "saves").generic_string();
    Roots roots{(root / "own").generic_string(), FindCheckpoint(saves, 0x862)};
    assert(roots.checkpoint.empty() && Scan(roots, Kind::Badge, leaving).empty());
    fs::create_directories(saves + "/0x00862 game/full 1");
    fs::create_directories(saves + "/0x00862 game/broken");
    fs::create_directories(saves + "/0x00863 other");
    roots.checkpoint = FindCheckpoint(saves, 0x862);
    assert(roots.checkpoint == saves + "/0x00862 game");

    data::Bytes badge(data::Info(Kind::Badge).bytes), back;
    badge[0] = 7;
    assert(Save(roots, Kind::Badge, "2027-01-01 10h00m00", "", badge, false));
    badge[0] = 8;
    assert(Save(roots, Kind::Badge, "2027-01-01 10h00m00", "", badge, false)); // 同じ秒でも前の物を残す
    assert(Save(roots, Kind::Badge, "2027-01-02 10h00m00", "", badge, false));
    for (int i = 0; i < 8; ++i) {
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "2027-01-03 10h00m%02d", i);
        badge[0] = std::uint8_t(i);
        assert(Save(roots, Kind::Badge, stamp, "Mi/do:ri. ", badge, true));
    }
    std::ofstream(saves + "/0x00862 game/broken/garden_plus.dat") << "short";
    std::ofstream(roots.own + "/badge/memo.txt") << "x";
    data::Bytes garden(data::GardenBytes);
    garden[data::GardenBytes - 1] = 42;
    std::ofstream(saves + "/0x00862 game/full 1/garden_plus.dat", std::ios::binary).write(reinterpret_cast<char *>(garden.data()), garden.size());

    const auto list = Scan(roots, Kind::Badge, leaving);
    assert(list.size() == 3 + KeepBefore + 1);
    assert(list[0].name == "2027-01-02 10h00m00.badge" && list[3].name == "before/000008 2027-01-03 10h00m07 Mi_do_ri.badge" && list[7].name == "before/000004 2027-01-03 10h00m03 Mi_do_ri.badge");
    assert(list.back().checkpoint && list.back().name == "full 1");
    assert(DisplayName(list[0]) == "2027-01-02 10h00m00" && DisplayName(list[3]) == "復元前: 2027-01-03 10h00m07 Mi_do_ri" && DisplayName(list.back()) == "Checkpoint: full 1");
    assert(Load(roots, Kind::Badge, list[3], back) && back[0] == 7 && Load(roots, Kind::Badge, list[2], back));
    assert(!Load(roots, Kind::Dream, list[0], back)); // 別の種類のフォルダには無い
    std::ofstream(roots.own + "/badge/" + list[0].name, std::ios::binary | std::ios::in).write("bad!", 4);
    assert(!Load(roots, Kind::Badge, list[0], back));

    // ベストフレンドは、番号の合う住人のファイルだけを取り出す。
    std::ofstream(saves + "/0x00862 game/full 1/friend3.dat", std::ios::binary).write(reinterpret_cast<char *>(data::Bytes(data::FriendBytes, 6).data()), data::FriendBytes);
    assert(!LoadFriends(roots, list.back(), 5, 7, back));
    auto *who = garden.data() + data::FirstResident + 2 * data::ResidentBytes + data::IdentityAt;
    who[0] = 5; who[22] = 7;
    std::ofstream(saves + "/0x00862 game/full 1/garden_plus.dat", std::ios::binary).write(reinterpret_cast<char *>(garden.data()), garden.size());
    assert(LoadFriends(roots, list.back(), 5, 7, back) && data::FriendOwned(back, 5, 7) && back.back() == 6 && !LoadFriends(roots, list.back(), 5, 8, back));

    FileSource source(roots, list.back());
    std::uint8_t last = 0;
    assert(source.Valid() && source.Read(data::GardenBytes - 1, &last, 1) && last == 42 && !source.Read(data::GardenBytes, &last, 1));
    namespace files = gohan::core::files;
    const auto from = roots.own + "/unfinished", to = roots.checkpoint + "/gohan 1";
    assert(files::MakeFolders(from.c_str()) && files::MoveFolder(from.c_str(), to.c_str()) && fs::is_directory(to));
    assert(files::MakeFolders(from.c_str()) && !files::MoveFolder(from.c_str(), to.c_str())); // 先にある物へ重ねない
    assert(files::RemoveFolder(from.c_str()) && !fs::exists(from));
    // 本体の時計を戻していても、今書いた控えは残り、番号の古い物から消える。
    badge[0] = 99;
    assert(Save(roots, Kind::Badge, "2020-01-01 00h00m00", "", badge, true));
    const auto again = Scan(roots, Kind::Badge, leaving);
    assert(again[3].name == "before/000009 2020-01-01 00h00m00.badge" && again[7].name.starts_with("before/000005") && again.size() == list.size());
    // 番号の無い名前が混ざっても、番号は進み、利用者が名前を付けた物は消さない。
    fs::rename(roots.own + "/badge/" + again[4].name, roots.own + "/badge/before/my copy.badge");
    for (int i = 0; i < 7; ++i) assert(Save(roots, Kind::Badge, "2027-02-01 00h00m00", "", badge, true));
    const auto mixed = Scan(roots, Kind::Badge, leaving);
    unsigned numbered = 0, newest = 0, mine = 0;
    for (const auto &e : mixed) {
        numbered += e.name.starts_with("before/0000");
        newest += e.name.starts_with("before/000016 ");
        mine += e.name == "before/my copy.badge" && DisplayName(e) == "復元前: my copy";
    }
    assert(numbered == KeepBefore && newest == 1 && mine == 1);
    leaving.Set();
    assert(Scan(roots, Kind::Badge, leaving).empty());
    fs::remove_all(root);
    std::puts("backup store: ok");
}
