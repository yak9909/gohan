#pragma once
#include "game/switch_watch.hpp"

// プレイヤーの切り替えの進め方。ゲームの呼び出しは Game に任せ、PC で試験する。
//   1. 断る理由が無ければ、相手の家の前へ出る部屋の移動を頼む
//   2. 古い部屋が片付き、新しい部屋がまだ無い時に、1 回だけ入れ替える
//   3. ベストフレンドのファイルを、新しい人の物で読み直す
namespace gohan::game::player_switch {
enum class Reason { None, Room, Moving, Online, Backup, Files, Friends, FriendsChanged, Saving, Same, Missing, Refused, Late, Load };
enum class Stage { Idle, Waiting, Loading };
enum class Event { None, Done, Cancelled, LoadFailed }; // Cancelled: 前の人のまま。LoadFailed: 替わったが、ベストフレンドが読めない
inline constexpr unsigned Residents = 4, TimeLimit = 1800;

// 入れ替えの直前にも同じ物を見る。
inline Reason Unsafe(const switch_watch::Sample &s) {
    using namespace switch_watch;
    if (s[Count] != 8 || s[Count + 1] || s[Count + 2]) return Reason::Online;
    for (unsigned i = FirstBackup; i < FirstBackup + 3; ++i) if (s[i]) return Reason::Backup;
    for (const unsigned i : {ExhibitionFile, MailFile, DesignFile}) if (s[i] || s[i + 1]) return Reason::Files;
    return s[FriendFile] && s[FriendFile + 1] == 1 ? Reason::None : Reason::Friends;
}
// Game: Read(標本) Saving() Loader()=読み込みの段 FriendsChanged() Current() Exists(n) Move(n) Swap(n) StartLoad() LoadEnded() FinishLoad()
template <class Game> class Machine {
  public:
    explicit Machine(Game game = {}) : game_(game) {}
    Stage At() const { return stage_; }
    Reason Why() const { return why_; }
    unsigned Target() const { return target_; }
    Reason Request(unsigned resident) {
        switch_watch::Sample s;
        if (stage_ != Stage::Idle || !game_.Read(s)) return Reason::Moving;
        if (s[switch_watch::NextRoom] < NoRoom || s[switch_watch::Requested] != 0xFFFF || !s[switch_watch::Actor]) return Reason::Moving;
        if (s[switch_watch::Room] != 0) return Reason::Room;
        if (const auto why = Check(s); why != Reason::None) return why;
        if (resident == game_.Current()) return Reason::Same;
        if (resident >= Residents || !game_.Exists(resident)) return Reason::Missing;
        if (!game_.Move(resident)) return Reason::Refused;
        target_ = resident;
        return Enter(Stage::Waiting), Reason::None;
    }
    Event Step() {
        if (stage_ == Stage::Idle) return Event::None;
        const bool late = ++frames_ > TimeLimit;
        return stage_ == Stage::Waiting ? Wait(late) : Load(late);
    }

  private:
    static constexpr std::uint32_t NoRoom = 0xA5, Loaded = 2, NoFile = 8; // NoFile: まだファイルの無い人。空で始まる
    void Enter(Stage next) { stage_ = next; frames_ = 0; }
    Event End(Event event, Reason why) {
        why_ = why;
        Enter(Stage::Idle);
        return event;
    }
    Reason Check(const switch_watch::Sample &s) {
        if (const auto why = Unsafe(s); why != Reason::None) return why;
        if (game_.Saving()) return Reason::Saving;
        if (game_.Loader() == Running) return Reason::Friends;
        return game_.FriendsChanged() ? Reason::FriendsChanged : Reason::None;
    }
    Event Wait(bool late) {
        switch_watch::Sample s;
        // 要求が消えたら、新しい部屋が作られ始めている。もう替えない。
        if (late || !game_.Read(s) || s[switch_watch::Requested] == 0xFFFF) return End(Event::Cancelled, Reason::Late);
        if (!switch_watch::Between(s)) return Event::None;
        if (const auto why = Check(s); why != Reason::None) return End(Event::Cancelled, why);
        if (!game_.Exists(target_)) return End(Event::Cancelled, Reason::Missing);
        game_.Swap(target_);
        Enter(Stage::Loading);
        return Event::None;
    }
    Event Load(bool late) {
        if (game_.FriendsReady()) return End(Event::Done, Reason::None);
        if (late) return End(Event::LoadFailed, Reason::Load);
        const auto state = game_.Loader();
        if (!state) { game_.StartLoad(); return Event::None; } // ほかの読み書きの間は始まらない。次のフレームにまた頼む
        if (!game_.LoadEnded()) return Event::None;
        if (state != Loaded && state != NoFile) return End(Event::LoadFailed, Reason::Load);
        game_.FinishLoad();
        return Event::None;
    }
    static constexpr std::uint32_t Running = 1;
    Game game_;
    Stage stage_ = Stage::Idle;
    Reason why_ = Reason::None;
    unsigned target_ = 0, frames_ = 0;
};
} // namespace gohan::game::player_switch
