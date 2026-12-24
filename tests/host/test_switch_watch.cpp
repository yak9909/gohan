// 部屋を移る間の値の記録。
#include "game/switch_watch.hpp"
#include <cassert>
#include <cstdio>
#include <map>

using namespace gohan::game::switch_watch;
namespace {
struct Fake {
    std::map<std::uint32_t, std::uint32_t> values;
    std::uint32_t bad = 0;
    bool Ok(std::uint32_t address, unsigned) const { return address != bad; }
    std::uint32_t Read(std::uint32_t address, unsigned bytes) const {
        const auto at = values.find(address);
        const auto value = at == values.end() ? 0 : at->second;
        return bytes == 4 ? value : value & ((1u << 8 * bytes) - 1);
    }
};
} // namespace
int main() {
    // 番号と欄の並びがずれていない
    assert(Fields[Requested].address == 0x94A3D0 && Fields[Scene].address == 0x94A3D8 && Fields[Making].address == 0x94A3C8);
    assert(Fields[Actor].address == 0xAA7994 && Fields[FirstBackup].address == 0xAA90DC);
    for (const auto &field : Fields) assert(field.address % field.bytes == 0);
    Fake game;
    game.values = {{0x94A3D0, 0xFFFF}, {0x94A3D8, 0x30001000}, {0x94A3C8, 1}, {0xAA7994, 0x30002000}};
    Sample s;
    assert(Take(game, s) && !Between(s) && Clean(s) && s[Count] == None); // 通信の管理役が無い
    game.values[NetManager] = 0x30100000;
    game.values[0x30100000 + 78492] = 8;
    assert(Take(game, s) && s[Count] == 8);
    Log log;
    for (int i = 0; i < 5; ++i) log.Add(s); // 同じ値は 1 行だけ
    game.values[0x94A3D0] = 1;
    assert(Take(game, s) && !Between(s)); // 要求だけでは、まだ古い部屋がある
    log.Add(s);
    game.values[0x94A3D8] = game.values[0x94A3C8] = game.values[0xAA7994] = 0;
    assert(Take(game, s) && Between(s));
    for (int i = 0; i < 3; ++i) log.Add(s);
    game.values[0xAA90E0] = 1; // 控えが残っている
    assert(Take(game, s) && Between(s) && !Clean(s));
    log.Add(s);
    game.values[0x94A3C8] = 1;
    assert(Take(game, s) && !Between(s));
    log.Add(s);
    assert(log.Times() == 1 && log.Longest() == 4 && log.Dirty() == 1);
    const auto text = log.Text();
    assert(text.find("frames 11, between 1, longest 4, dirty 1, lost 0\n1 部屋=0") == 0);
    assert(text.find("\n6 要求=1\n7 [間] 場面=0 作り始め=0 自分の実体=0\n10 [間] 控え 持ち物=1\n11 作り始め=1\n") != std::string::npos);
    for (std::uint32_t i = 0; i < Log::Max * 2; ++i) { s[0] = i & 1; log.Add(s); }
    assert(log.Text().find("lost 0\n") == std::string::npos); // あふれたら数だけ残す
    game.bad = 0x95133A;
    assert(!Take(game, s));
    std::puts("switch_watch OK");
}
