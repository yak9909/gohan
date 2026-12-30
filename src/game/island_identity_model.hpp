#pragma once
#include "game/island_identity.hpp"

namespace gohan::game::island_identity::detail {
using Address = std::uintptr_t;
struct Context {
    Address net = 0, scene = 0, framework = 0, system = 0, manager = 0, actor = 0, save = 0;
    std::uint32_t id = 0;
    unsigned room = 0, own = 4, registered = 0, active = 0;
    bool stable = false;
    bool operator==(const Context &) const = default;
};
constexpr bool ValidContext(const Context &c) {
    return c.stable && c.net && c.scene && c.framework && c.system && c.manager && c.actor && c.save &&
        c.id && c.own < 4 && c.registered <= 15 && c.active <= 15;
}
constexpr bool Eligible(const Context &c, unsigned slot) {
    return slot < 4 && (slot == c.own || (c.registered & c.active & (1u << slot)));
}
// 受信したゲーム名欄を画面用の固定長へ。壊れた終端・制御文字・Unicodeの途中は不採用。
constexpr Resident MakeResident(PlayerId id, const std::array<char16_t, 9> &name) {
    if (!ValidPlayerId(id) || !name[0]) return {};
    Resident result{id, {}};
    for (unsigned i = 0; i < name.size(); ++i) {
        const auto c = name[i];
        if (!c) return result;
        if (i == name.size() - 1 || c < 0x20 || c == 0x7F || c == 0xFFFE || c == 0xFFFF ||
            (c >= 0x2028 && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) ||
            (c >= 0xDC00 && c <= 0xDFFF)) return {};
        result.name[i] = c;
        if (c >= 0xD800 && c <= 0xDBFF) {
            if (i + 1 >= name.size() - 1 || name[i + 1] < 0xDC00 || name[i + 1] > 0xDFFF) return {};
            ++i;
            result.name[i] = name[i];
        }
    }
    return {};
}
struct Slot {
    Address save = 0;
    unsigned mapping = 8;
    Resident resident{};
    bool operator==(const Slot &) const = default;
};
// 島の先頭枠は専用の写しを使い、残りの参加枠は受信時に順に割り当てる。
constexpr bool IslandMapping(unsigned slot, unsigned mapping) {
    return slot < 4 && mapping == (slot == 0 ? 7u : slot + 3);
}
constexpr bool ValidSlot(const Context &c, unsigned slot, const Slot &value) {
    if (!value.save || !value.resident.id) return false;
    // 自分は自分のセーブだけ。他人の写しが本人と重なる場合は使わない。
    return slot == c.own ? value.save == c.save :
        value.save != c.save && IslandMapping(slot, value.mapping);
}
template<class Source> bool CollectVerified(Source &source, VerifiedSnapshot &out, std::uint32_t expected = 0) {
    out = {};
    const auto before = source.Current();
    if (!ValidContext(before) || (expected && before.id != expected)) return false;
    VerifiedSnapshot next{};
    next.snapshot.session = before.id;
    next.own = before.own;
    next.registered = before.registered;
    next.active = before.active;
    for (unsigned slot = 0; slot < 4; ++slot) {
        if (!Eligible(before, slot)) continue;
        const auto a = source.Player(before, slot);
        if (ValidSlot(before, slot, a) && a == source.Player(before, slot)) {
            next.snapshot.players[slot] = a.resident;
            next.ready |= 1u << slot;
        }
    }
    if (before != source.Current()) return false;
    out = next;
    return true;
}
template<class Source> bool Collect(Source &source, Snapshot &out) {
    VerifiedSnapshot next{};
    const bool ok = CollectVerified(source, next);
    out = next.snapshot;
    return ok;
}
}
