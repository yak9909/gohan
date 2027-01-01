#include "game/backup_data.hpp"
#include "core/crc32.hpp"
#include "core/utf.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace gohan::game::backup {
namespace {
constexpr std::uint32_t Patterns = 0x2C, PatternOrder = 0x548C, Badges = 0x55DC, DreamAt = 0x56F0, PhotoFlag = 0x5734, PhotoAt = 0x5738;
constexpr std::uint32_t Board = 0x6E2B8;
constexpr std::uint32_t DreamFlags = 0x5712, DreamPublic = 8; // 夢を公開している印。同じバイトに、ほかの印もある
constexpr std::uint32_t PhotoBytes = 0x1400, DreamNumber = 12, DreamBytes = DreamNumber + 1, BadgeValues = 24 * 8, BadgeBytes = BadgeValues + 24;
constexpr unsigned PhotoWidth = 64, PhotoHeight = 104;
constexpr KindInfo Table[Kinds] = {
    {"photo", ".jpg", PhotoBytes, true, true, 1},
    {"dream", ".dream", DreamBytes, false, true, 1},
    {"badge", ".badge", BadgeBytes, false, true, 1},
    {"design", ".acnl", DesignBytes, true, true, DesignCount},
    {"designs", ".designs", DesignBytes * DesignCount + DesignCount, false, true, 1},
    {"post", ".post", PostBytes, true, false, PostCount},
    {"board", ".board", PostBytes * PostCount, false, false, 1},
    {"friend", ".friend", FriendBytes + FriendOwnerBytes, false, true, 1},
};
struct Header { char magic[4]; std::uint16_t version, kind; std::uint32_t bytes, crc; };
static_assert(sizeof(Header) == 16);
constexpr char Magic[4] = {'G', 'H', 'B', 'K'};
constexpr std::uint16_t Version = 1;

std::uint32_t ResidentAt(unsigned resident) { return FirstResident + ResidentBytes * resident; }
std::uint16_t Half(const std::uint8_t *at) { return std::uint16_t(at[0] | at[1] << 8); }
bool Terminated(const std::uint8_t *text, unsigned chars) {
    for (unsigned i = 0; i < chars; ++i) if (!Half(text + 2 * i)) return true;
    return false;
}
std::string Text(const std::uint8_t *text, unsigned chars) {
    char16_t wide[64]{};
    for (unsigned i = 0; i < chars && i + 1 < std::size(wide); ++i) {
        wide[i] = Half(text + 2 * i);
        if (!wide[i]) break;
        if (wide[i] < 0x20) wide[i] = u' '; // 改行とゲームの命令は、行の字にしない
    }
    char out[256];
    core::ToUtf8(std::u16string_view(wide), out, sizeof(out));
    return out;
}
bool OrderValid(const std::uint8_t *order) {
    unsigned seen = 0;
    for (unsigned i = 0; i < DesignCount; ++i) {
        if (order[i] >= DesignCount) return false;
        seen |= 1u << order[i];
    }
    return seen == (1u << DesignCount) - 1;
}
bool DesignValid(const std::uint8_t *d) { return Terminated(d, 21) && Terminated(d + 0x2C, 9) && Terminated(d + 0x42, 9) && d[0x69] <= 9 && !d[0x6A] && !d[0x6B]; }
bool PostValid(const std::uint8_t *p) { return Terminated(p, 9) && Terminated(p + 18, 9) && Terminated(p + 36, 0xC1); }
bool PostUsed(const std::uint8_t *p) { return p[0x1AA] & 1; }
bool BoardValid(const std::uint8_t *board) {
    for (unsigned i = 0; i < PostCount; ++i) if (!PostValid(board + i * PostBytes)) return false;
    return true;
}
// ゲームは決まった大きさの写真だけを開く。違う絵を渡さない。
bool PhotoValid(const std::uint8_t *p, std::size_t size) {
    if (size < 4 || p[0] != 0xFF || p[1] != 0xD8) return false;
    bool frame = false;
    for (std::size_t i = 2; i + 4 <= size && p[i] == 0xFF;) {
        const unsigned mark = p[i + 1], bytes = p[i + 2] << 8 | p[i + 3];
        if (bytes < 2 || i + 2 + bytes > size) return false;
        if (mark == 0xC0) {
            if (bytes < 17 || p[i + 4] != 8 || (p[i + 5] << 8 | p[i + 6]) != int(PhotoHeight) || (p[i + 7] << 8 | p[i + 8]) != int(PhotoWidth) || p[i + 9] != 3) return false;
            frame = true;
        } else if (mark == 0xC1 || mark == 0xC2) return false; // 本体の形式と違う
        i += 2 + bytes;
        if (mark != 0xDA) continue;
        for (; frame && i + 2 <= size; ++i) if (p[i] == 0xFF && p[i + 1] == 0xD9) return true;
        return false;
    }
    return false;
}
bool Slot(Source &source, unsigned resident, unsigned index, std::uint32_t &at) {
    std::uint8_t order[DesignCount];
    if (index >= DesignCount || !source.Read(ResidentAt(resident) + PatternOrder, order, sizeof(order)) || !OrderValid(order)) return false;
    at = ResidentAt(resident) + Patterns + order[index] * DesignBytes;
    return true;
}
} // namespace

const KindInfo &Info(Kind kind) { return Table[unsigned(kind)]; }

bool Extract(Source &source, Kind kind, unsigned resident, unsigned index, Bytes &out) {
    const auto &info = Info(kind);
    if (resident >= Residents || index >= info.choices) return false;
    const auto base = ResidentAt(resident);
    out.assign(info.bytes, 0);
    auto *data = out.data();
    bool ok = false;
    std::uint32_t at = 0;
    switch (kind) {
    case Kind::Photo: {
        std::uint8_t has[4]{};
        ok = source.Read(base + PhotoFlag, has, sizeof(has)) && has[0] && source.Read(base + PhotoAt, data, info.bytes);
        break;
    }
    case Kind::Dream: // 番号が無ければ保存しない
        ok = source.Read(base + DreamAt, data, DreamNumber) && (data[8] & 1) && source.Read(base + DreamFlags, data + DreamNumber, 1);
        data[DreamNumber] = data[DreamNumber] & DreamPublic ? 1 : 0;
        break;
    case Kind::Badge: ok = source.Read(base + Badges, data, info.bytes); break;
    case Kind::Design: ok = Slot(source, resident, index, at) && source.Read(at, data, info.bytes); break;
    case Kind::Designs:
        ok = source.Read(base + Patterns, data, DesignBytes * DesignCount) &&
             source.Read(base + PatternOrder, data + DesignBytes * DesignCount, DesignCount);
        break;
    case Kind::Post: ok = source.Read(Board + index * PostBytes, data, info.bytes) && PostUsed(data); break;
    case Kind::Board: ok = source.Read(Board, data, info.bytes); break;
    case Kind::Friend: return false; // 庭の外にある
    }
    return ok && Normalize(kind, out);
}

bool Blank(Source &source, Kind kind, unsigned resident, unsigned index) {
    if (resident >= Residents || index >= Info(kind).choices) return false;
    std::uint8_t mark = 1;
    switch (kind) {
    case Kind::Photo: return source.Read(ResidentAt(resident) + PhotoFlag, &mark, 1) && !mark;
    case Kind::Dream: return source.Read(ResidentAt(resident) + DreamAt + 8, &mark, 1) && !(mark & 1);
    case Kind::Post: return source.Read(Board + index * PostBytes + 0x1AA, &mark, 1) && !(mark & 1);
    default: return false;
    }
}

bool Normalize(Kind kind, Bytes &payload) {
    const auto &info = Info(kind);
    if (kind == Kind::Photo ? payload.size() > info.bytes || !PhotoValid(payload.data(), payload.size())
                            : payload.size() != info.bytes && !(kind == Kind::Design && payload.size() == PlainDesignBytes)) return false;
    // 服などは 4 面が要る。1 面だけのファイルは、1 面で足りる種類だけを受け取る。
    if (kind == Kind::Design && payload.size() == PlainDesignBytes && payload[0x69] < 6) return false;
    payload.resize(info.bytes);
    const auto *data = payload.data();
    switch (kind) {
    case Kind::Photo: return true;
    case Kind::Dream: return data[8] == 1 && data[DreamNumber] <= 1;
    case Kind::Badge: return std::all_of(data + BadgeValues, data + BadgeBytes, [](std::uint8_t step) { return step <= 3; });
    case Kind::Design: return DesignValid(data);
    case Kind::Designs:
        for (unsigned i = 0; i < DesignCount; ++i) if (!DesignValid(data + i * DesignBytes)) return false;
        return OrderValid(data + DesignCount * DesignBytes);
    case Kind::Post: return PostValid(data) && PostUsed(data);
    case Kind::Board: return BoardValid(data);
    case Kind::Friend: return Half(data) && Half(data + 2); // 中身の検査値は、戻す時にゲームの関数で見る
    }
    return false;
}

bool Plan(Source &source, Kind kind, unsigned resident, unsigned index, const Bytes &payload,
          std::array<std::uint8_t, 4> &scratch, std::vector<Edit> &edits) {
    const auto &info = Info(kind);
    edits.clear();
    if (resident >= Residents || index >= info.choices || payload.size() != info.bytes) return false;
    const auto base = ResidentAt(resident);
    const std::span<const std::uint8_t> all(payload);
    std::uint32_t at = 0;
    switch (kind) {
    case Kind::Photo:
        scratch = {1, 0, 0, 0};
        edits = {{base + PhotoAt, all}, {base + PhotoFlag, scratch}}; // 印は絵の後
        return true;
    case Kind::Dream:
        if (!source.Read(base + DreamFlags, scratch.data(), 1)) return false;
        scratch[0] = std::uint8_t((scratch[0] & ~DreamPublic) | (payload[DreamNumber] ? DreamPublic : 0));
        edits = {{base + DreamAt, all.first(DreamNumber)}, {base + DreamFlags, std::span(scratch).first(1)}};
        return true;
    case Kind::Badge: edits = {{base + Badges, all}}; return true;
    case Kind::Design:
        if (!Slot(source, resident, index, at)) return false;
        edits = {{at, all}};
        return true;
    case Kind::Designs:
        edits = {{base + Patterns, all.first(DesignBytes * DesignCount)}, {base + PatternOrder, all.last(DesignCount)}};
        return true;
    case Kind::Post: edits = {{Board + index * PostBytes, all}}; return true;
    case Kind::Board: edits = {{Board, all}}; return true;
    case Kind::Friend: return false;
    }
    return false;
}

Bytes Pack(Kind kind, const Bytes &payload) {
    if (Info(kind).raw) return payload;
    Header header{{}, Version, std::uint16_t(kind), std::uint32_t(payload.size()), core::Crc32(payload)};
    std::memcpy(header.magic, Magic, sizeof(Magic));
    Bytes file(sizeof(header) + payload.size());
    std::memcpy(file.data(), &header, sizeof(header));
    std::copy(payload.begin(), payload.end(), file.begin() + sizeof(header));
    return file;
}
bool Unpack(Kind kind, const Bytes &file, Bytes &payload) {
    payload.clear();
    if (Info(kind).raw) payload = file;
    else {
        Header header;
        if (file.size() < sizeof(header)) return false;
        std::memcpy(&header, file.data(), sizeof(header));
        if (std::memcmp(header.magic, Magic, sizeof(Magic)) || header.version != Version || header.kind != unsigned(kind) ||
            header.bytes != file.size() - sizeof(header)) return false;
        payload.assign(file.begin() + sizeof(header), file.end());
        if (core::Crc32(payload) != header.crc) return false;
    }
    return Normalize(kind, payload);
}

bool ResidentName(Source &source, unsigned resident, std::string &out) {
    std::uint8_t who[IdentityBytes];
    if (resident >= Residents || !source.Read(ResidentAt(resident) + IdentityAt, who, sizeof(who)) || !Half(who) || !Half(who + 22)) return false;
    out = Text(who + 2, 9);
    return true;
}
std::string FileLabel(Source &source, Kind kind, unsigned resident, const Bytes &payload) {
    std::string name;
    if (kind == Kind::Design) return Text(payload.data(), 21);
    if (Info(kind).resident) ResidentName(source, resident, name);
    return name;
}
unsigned FindResident(Source &source, std::uint16_t player, std::uint16_t town) {
    for (unsigned i = 0; i < Residents; ++i) {
        std::uint8_t who[24];
        if (source.Read(ResidentAt(i) + IdentityAt, who, sizeof(who)) && player && Half(who) == player && Half(who + 22) == town) return i;
    }
    return Residents;
}
Bytes FriendPayload(std::uint16_t player, std::uint16_t town, std::span<const std::uint8_t> file) {
    Bytes out{std::uint8_t(player), std::uint8_t(player >> 8), std::uint8_t(town), std::uint8_t(town >> 8)};
    out.insert(out.end(), file.begin(), file.end());
    return out;
}
bool FriendOwned(const Bytes &payload, std::uint16_t player, std::uint16_t town) {
    return payload.size() == FriendBytes + FriendOwnerBytes && Half(payload.data()) == player && Half(payload.data() + 2) == town;
}
bool ChoiceName(Source &source, Kind kind, unsigned resident, unsigned index, std::string &out) {
    Bytes data;
    if (!Extract(source, kind, resident, index, data)) return false;
    char number[8];
    std::snprintf(number, sizeof(number), "%u ", index + 1);
    out = number + (kind == Kind::Design ? Text(data.data(), 21) : Text(data.data() + 36, 16));
    return true;
}
} // namespace gohan::game::backup
