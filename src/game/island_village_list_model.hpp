#pragma once
#include "game/island_session_types.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace gohan::game::island_village_list {
namespace detail {
// ゲームの一覧が保持する文字列の末尾に合わせた値の準備。
// ネットワークの一覧や個人名を複製せず、表示に必要な数値だけ持つ。
struct Row {
    std::array<char16_t, 22> id{};
    std::array<char16_t, 20> population{};
    std::uint8_t people = 0;
};
constexpr Row MakeRow(island_sessions::Session session) {
    Row row;
    const auto text = island_sessions::Format(session);
    std::copy(text.id.begin(), text.id.end(), row.id.begin());
    std::size_t n = 0;
    for (auto c : text.population) {
        if (!c) break;
        row.population[n++] = c;
    }
    row.population[n++] = u' ';
    for (auto c : text.reception) {
        if (!c) break;
        row.population[n++] = c;
    }
    row.people = std::min<std::uint8_t>(session.players, 4);
    return row;
}
struct Rows {
    std::array<island_sessions::Session, island_sessions::MaxSessions> values{};
    std::size_t count = 0;
    bool Set(std::span<const island_sessions::Session> source) {
        if (count || source.empty() || source.size() > values.size()) return false;
        std::copy(source.begin(), source.end(), values.begin());
        count = source.size();
        return true;
    }
    void Clear() { count = 0; values = {}; }
};

struct Identity {
    std::uintptr_t actor = 0;
    std::uint32_t serial = 0;
    bool operator==(const Identity &) const = default;
};
constexpr bool Same(Identity a, Identity b) { return a.actor && a == b; }
constexpr bool RestoreSlot(Identity saved, Identity live, std::uintptr_t current, std::uintptr_t plugin) {
    return Same(saved,live) && current==plugin;
}
constexpr unsigned ProcessSlot(std::uint32_t serial) {
    const auto low = serial & 0x3ffu;
    return serial >= 0x400 && low < 0x200 ? low + 0x200 : low;
}

// 閲覧待ちの間は純正一覧の項目入力を動かすが、その決定値を親の通信処理へ渡さない。
// 退場の指示があれば元の退場だけを開始し、それ以外は表示を保つ。
enum class Action { Draw, ReadOnly, Close, Destroy };
constexpr Action Decide(bool same, bool wait, bool cancel, bool close_button, bool failed) {
    if (!same || failed) return Action::Destroy;
    if (!wait) return Action::Draw;
    return cancel || close_button ? Action::Close : Action::ReadOnly;
}
} // namespace detail
} // namespace gohan::game::island_village_list
