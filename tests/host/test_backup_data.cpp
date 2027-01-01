#include "game/backup_data.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace gohan::game::backup;

struct Image final : Source {
    Bytes data = Bytes(GardenBytes);
    bool Read(std::uint32_t at, void *out, std::uint32_t bytes) override {
        if (at > data.size() || bytes > data.size() - at) return false;
        std::memcpy(out, data.data() + at, bytes);
        return true;
    }
    std::uint8_t *At(unsigned resident, std::uint32_t at) { return data.data() + FirstResident + resident * ResidentBytes + at; }
};
void Text(std::uint8_t *at, const char16_t *text) { for (; *text; ++text, at += 2) { at[0] = std::uint8_t(*text); at[1] = std::uint8_t(*text >> 8); } }
Bytes Jpeg(unsigned width = 64, unsigned height = 104) {
    Bytes p{0xFF, 0xD8, 0xFF, 0xC0, 0, 17, 8, std::uint8_t(height >> 8), std::uint8_t(height), std::uint8_t(width >> 8), std::uint8_t(width), 3, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1,
            0xFF, 0xDA, 0, 2, 1, 2, 3, 0xFF, 0xD9};
    return p;
}
Image Town() {
    Image t;
    for (unsigned r = 0; r < 2; ++r) {
        t.At(r, IdentityAt)[0] = std::uint8_t(r + 1); t.At(r, IdentityAt)[22] = 9;
        Text(t.At(r, IdentityAt) + 2, r ? u"ふたり" : u"ひとり");
        for (unsigned i = 0; i < DesignCount; ++i) {
            auto *d = t.At(r, 0x2C + i * DesignBytes);
            Text(d, u"絵"); d[2] = std::uint8_t(u'0' + i); d[0x68] = 0x0A; d[0x69] = 9; d[0x6C] = std::uint8_t(i + 1);
            t.At(r, 0x548C)[i] = std::uint8_t(9 - i); // 並びは逆
        }
        t.At(r, 0x55DC)[192] = 3;
    }
    auto *post = t.data.data() + 0x6E2B8 + 2 * PostBytes;
    Text(post + 36, u"きじ\nふたつめ"); post[0x1AA] = 0x21;
    return t;
}
// 書き戻して、変わった範囲が書く所だけかを見る。
void Apply(Image &town, Kind kind, unsigned resident, unsigned index, const Bytes &payload) {
    const auto before = town.data;
    std::array<std::uint8_t, 4> scratch;
    std::vector<Edit> edits;
    assert(Plan(town, kind, resident, index, payload, scratch, edits));
    Bytes inside(GardenBytes);
    for (const auto &e : edits) {
        assert(e.offset + e.data.size() <= GardenBytes);
        std::memcpy(town.data.data() + e.offset, e.data.data(), e.data.size());
        std::memset(inside.data() + e.offset, 1, e.data.size());
    }
    for (unsigned i = 0; i < GardenBytes; ++i) assert(inside[i] || before[i] == town.data[i]);
}
int main() {
    auto town = Town();
    Bytes out, back;
    std::string name;
    assert(ResidentName(town, 1, name) && name == "ふたり" && !ResidentName(town, 2, name) && !ResidentName(town, 4, name));

    // 写真: 無ければ保存しない。大きさの違う絵・途中で切れた絵は受け取らない。
    assert(!Extract(town, Kind::Photo, 0, 0, out) && Blank(town, Kind::Photo, 0, 0) && !Blank(town, Kind::Badge, 0, 0));
    assert(Blank(town, Kind::Post, 0, 0) && !Blank(town, Kind::Post, 0, 2) && Blank(town, Kind::Dream, 0, 0));
    back = Jpeg();
    assert(Normalize(Kind::Photo, back) && back.size() == 0x1400);
    Apply(town, Kind::Photo, 1, 0, back);
    assert(!Blank(town, Kind::Photo, 1, 0) && Extract(town, Kind::Photo, 1, 0, out) && out == back && !Extract(town, Kind::Photo, 0, 0, out));
    for (Bytes bad : {Jpeg(104, 64), Jpeg(640, 480), Bytes{0xFF, 0xD8}, Bytes{}, Bytes(0x1400)}) assert(!Normalize(Kind::Photo, bad));
    back = Jpeg(); back.resize(back.size() - 1); assert(!Normalize(Kind::Photo, back));
    back = Jpeg(); back.resize(0x1401); assert(!Normalize(Kind::Photo, back));

    // デザイン: 画面の並びから実際の枠を求める。並び順は変えない。
    assert(Extract(town, Kind::Design, 0, 0, out) && out[0x6C] == 10);
    assert(ChoiceName(town, Kind::Design, 0, 0, name) && name.starts_with("1 "));
    assert(!Extract(town, Kind::Design, 0, 10, out));
    Extract(town, Kind::Design, 0, 0, out);
    Apply(town, Kind::Design, 1, 9, out);
    assert(town.At(1, 0x2C)[0x6C] == 10 && town.At(1, 0x548C)[9] == 0);
    Bytes plain(out.begin(), out.begin() + PlainDesignBytes);
    assert(Normalize(Kind::Design, plain) && plain.size() == DesignBytes);
    plain.resize(PlainDesignBytes); plain[0x69] = 0; assert(!Normalize(Kind::Design, plain)); // 服に 1 面は足りない
    out[0x69] = 10; assert(!Normalize(Kind::Design, out));
    out[0x69] = 9; out[0x68] = 0; assert(Normalize(Kind::Design, out)); // 0x0A でない物もゲームにある
    out[0x69] = 9; std::memset(out.data(), 'A', 42); assert(!Normalize(Kind::Design, out)); // 題が終わらない
    town.At(0, 0x548C)[0] = 8; assert(!Extract(town, Kind::Design, 0, 0, out) && !Extract(town, Kind::Designs, 0, 0, out)); // 並びの重なり
    town.At(0, 0x548C)[0] = 9;

    // 掲示板: 使っている記事だけ。改行は行の字にしない。
    assert(!Extract(town, Kind::Post, 0, 0, out) && Extract(town, Kind::Post, 0, 2, out));
    assert(ChoiceName(town, Kind::Post, 0, 2, name) && name == "3 きじ ふたつめ");
    Apply(town, Kind::Post, 0, 14, out);
    std::memset(out.data() + 36, 'A', 0xC1 * 2); assert(!Normalize(Kind::Post, out));

    // 夢番地は、番号が無ければ保存しない。
    assert(!Extract(town, Kind::Dream, 0, 0, out));
    town.At(0, 0x56F0)[0] = 5; town.At(0, 0x56F0)[8] = 1;
    // 公開の印だけを変え、同じバイトのほかの印を残す。
    town.At(0, 0x5712)[0] = 0xF8; town.At(1, 0x5712)[0] = 0x12;
    assert(Extract(town, Kind::Dream, 0, 0, out) && out.back() == 1);
    Apply(town, Kind::Dream, 1, 0, out); assert(town.At(1, 0x5712)[0] == 0x1A && town.At(1, 0x56F0)[0] == 5);
    out.back() = 0; Apply(town, Kind::Dream, 1, 0, out); assert(town.At(1, 0x5712)[0] == 0x12);
    assert(FileLabel(town, Kind::Dream, 1, out) == "ふたり" && FileLabel(town, Kind::Board, 1, out).empty());
    town.At(1, 0x55DC)[192] = 4; assert(!Extract(town, Kind::Badge, 1, 0, out)); // 段階は 3 まで

    // ベストフレンド: 庭の中には無い。持ち主の番号が合う物だけを使う。
    assert(!Extract(town, Kind::Friend, 0, 0, out) && FindResident(town, 2, 9) == 1 && FindResident(town, 2, 8) == Residents && FindResident(town, 0, 0) == Residents);
    out = FriendPayload(0x1234, 9, Bytes(FriendBytes, 5));
    assert(Unpack(Kind::Friend, Pack(Kind::Friend, out), back) && back == out && FriendOwned(back, 0x1234, 9) && !FriendOwned(back, 0x1235, 9) && !FriendOwned(Bytes(4), 0, 0));

    // 見出しのあるファイル: 往復、壊れた物、別の種類、長さ違い。
    for (const auto kind : {Kind::Dream, Kind::Badge, Kind::Designs, Kind::Board}) {
        assert(Extract(town, kind, 0, 0, out) && out.size() == Info(kind).bytes);
        auto file = Pack(kind, out);
        assert(file.size() == out.size() + 16 && Unpack(kind, file, back) && back == out);
        Apply(town, kind, 1, 0, back);
        const auto other = kind == Kind::Badge ? Kind::Dream : Kind::Badge;
        assert(!Unpack(other, file, back));
        file.back() ^= 1; assert(!Unpack(kind, file, back)); file.back() ^= 1;
        file.push_back(0); assert(!Unpack(kind, file, back));
        file.resize(8); assert(!Unpack(kind, file, back));
    }
    std::puts("backup data: ok");
}
