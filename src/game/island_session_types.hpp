#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace gohan::game::island_sessions {
enum class Reception : std::uint8_t { Unknown, Open, Closed };
struct Session {
    std::uint32_t id = 0;
    std::uint8_t players = 0;
    std::uint8_t capacity = 0;
    Reception reception = Reception::Unknown;
};
inline constexpr std::size_t MaxSessions = 18;
// 本人と村のIDの組。いずれかが未読/無効なら所有を証明できない。
constexpr std::uint32_t ResidentKey(std::uint16_t player,std::uint16_t town) {
    return player && town ? std::uint32_t(player) | (std::uint32_t(town)<<16) : 0;
}

// 参加可否の入口。表示時の値だけでは参加確定できないため、通信側で再確認する。
constexpr bool CanJoin(Session value) {
    return value.id && value.players && value.capacity <= 4 &&
           value.players < value.capacity && value.reception == Reception::Open;
}

// 純正一覧へ渡す表示。個人名・持ち主の番号などは持たない。
struct SessionText {
    std::array<char16_t, 9> id{};
    std::array<char16_t, 8> population{};
    std::array<char16_t, 4> reception{};
};
constexpr SessionText Format(Session value) {
    SessionText text;
    constexpr char16_t hex[] = u"0123456789ABCDEF";
    for (unsigned i = 0; i < 8; ++i)
        text.id[i] = hex[(value.id >> (28 - 4 * i)) & 0xFu];
    unsigned at = 0;
    const auto digits = [&](unsigned number) {
        if (number >= 100) text.population[at++] = char16_t(u'0' + number / 100);
        if (number >= 10) text.population[at++] = char16_t(u'0' + number / 10 % 10);
        text.population[at++] = char16_t(u'0' + number % 10);
    };
    digits(value.players);
    text.population[at++] = u'/';
    if (value.capacity) digits(value.capacity);
    else text.population[at++] = u'?';
    if (value.reception == Reception::Open) text.reception = {u'受', u'付', u'中', 0};
    else if (value.reception == Reception::Closed) text.reception = {u'不', u'可', 0, 0};
    else text.reception = {u'不', u'明', 0, 0};
    return text;
}
}
