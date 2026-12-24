#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// 部屋を移る間に、プレイヤーの切り替えに関わる値がどう動くかを記録する。読むだけで、ゲームの値は変えない。
namespace gohan::game::switch_watch {
struct Field {
    const char *name;
    std::uint32_t address;
    unsigned bytes; // 1・2・4
};
inline constexpr Field Fields[] = {
    {"部屋", 0x95133A, 1}, {"次の部屋", 0x95133B, 1}, {"要求", 0x94A3D0, 2}, {"場面", 0x94A3D8, 4}, {"作り始め", 0x94A3C8, 1},
    {"地図", 0x949C4C, 4}, {"自分の実体", 0xAA7994, 4}, {"セーブ", 0xAA914C, 4}, {"住人番号", 0xAA7990, 4},
    // 0 でない間は、持ち物・手の道具・衣装の控えがある
    {"控え 道具", 0xAA90DC, 4}, {"控え 持ち物", 0xAA90E0, 1}, {"控え 衣装", 0xAA90E1, 1},
    // 人ごとの別ファイルの、置き場と読み込み済みの印
    {"展示", 0x97C008, 4}, {"展示 済", 0x97C004, 1}, {"フレンド", 0x97C030, 4}, {"フレンド 済", 0x97C02C, 1},
    {"手紙", 0x97C058, 4}, {"手紙 済", 0x97C054, 1}, {"デザイン", 0x97C080, 4}, {"デザイン 済", 0x97C07C, 1},
};
inline constexpr unsigned Count = sizeof(Fields) / sizeof(Fields[0]);
enum Index : unsigned { Room = 0, NextRoom = 1, Requested = 2, Scene = 3, Making = 4, Actor = 6, FirstBackup = 9, ExhibitionFile = 12, FriendFile = 14, MailFile = 16, DesignFile = 18 };
// 通信の管理役の中の値。管理役が無ければ None。
inline constexpr std::uint32_t NetManager = 0x94D644, None = 0xFFFFFFFF;
struct NetField { const char *name; std::uint32_t offset; };
inline constexpr NetField NetFields[] = {{"切断で戻す番号", 78492}, {"通信 1", 78508}, {"通信 2", 78510}};
inline constexpr unsigned NetCount = 3;
using Sample = std::array<std::uint32_t, Count + NetCount>;

// Memory: Ok(番地, 長さ) と Read(番地, 長さ)。
template <class Memory> bool Take(const Memory &memory, Sample &out) {
    for (unsigned i = 0; i < Count; ++i) {
        if (!memory.Ok(Fields[i].address, Fields[i].bytes)) return false;
        out[i] = memory.Read(Fields[i].address, Fields[i].bytes);
    }
    const auto net = memory.Ok(NetManager, 4) ? memory.Read(NetManager, 4) : 0;
    for (unsigned i = 0; i < NetCount; ++i)
        out[Count + i] = net && memory.Ok(net + NetFields[i].offset, 1) ? memory.Read(net + NetFields[i].offset, 1) : None;
    return true;
}
// 古い部屋が片付き、新しい部屋がまだ無い時。
inline bool Between(const Sample &s) { return s[Requested] != 0xFFFF && !s[Scene] && !s[Making] && !s[Actor]; }
// その時に、控えや別ファイルが残っていないか。
inline bool Clean(const Sample &s) {
    for (unsigned i = FirstBackup; i < Count; ++i) if (s[i]) return false;
    return true;
}
class Log {
  public:
    static constexpr std::size_t Max = 600;
    void Add(const Sample &now) {
        ++frame_;
        if (Between(now)) {
            if (!run_++) { ++times_; }
            if (run_ > longest_) longest_ = run_;
            if (!Clean(now)) ++dirty_;
        } else run_ = 0;
        if (!entries_.empty() && entries_.back().sample == now) return;
        if (entries_.size() >= Max) { ++lost_; return; }
        entries_.push_back({frame_, now});
    }
    unsigned Times() const { return times_; }     // 間の時が来た回数
    unsigned Longest() const { return longest_; } // 続いたフレームの最長
    unsigned Dirty() const { return dirty_; }     // 間の時に、控えなどが残っていたフレームの数
    std::string Text() const {
        char line[96];
        std::snprintf(line, sizeof(line), "frames %u, between %u, longest %u, dirty %u, lost %u\n", frame_, times_, longest_, dirty_, lost_);
        std::string out = line;
        const Sample *before = nullptr;
        for (const auto &entry : entries_) {
            std::snprintf(line, sizeof(line), "%u%s", entry.frame, Between(entry.sample) ? " [間]" : "");
            out += line;
            for (unsigned i = 0; i < entry.sample.size(); ++i) {
                if (before && (*before)[i] == entry.sample[i]) continue; // 変わった物だけ
                std::snprintf(line, sizeof(line), " %s=%X", i < Count ? Fields[i].name : NetFields[i - Count].name, unsigned(entry.sample[i]));
                out += line;
            }
            out += '\n';
            before = &entry.sample;
        }
        return out;
    }

  private:
    struct Entry { unsigned frame; Sample sample; };
    std::vector<Entry> entries_;
    unsigned frame_ = 0, run_ = 0, times_ = 0, longest_ = 0, dirty_ = 0, lost_ = 0;
};
bool Read(Sample &out); // 実機の値を読む
} // namespace gohan::game::switch_watch
