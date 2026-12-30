#pragma once
#include "game/drop.hpp"
#include "game/look_packets.hpp"
#include "game/villager_plan.hpp"
#include <cstdint>
#include <cstring>

// ドロップ方法とドロップアニメの、ゲームに触らない部分: 表、状態の知らせの中身、相手への知らせ、進め方。PC で試験する。
namespace gohan::game::drop {
using villager::Cell;
using villager::ItemWord;
using villager::PlaceNotice;
using look_sync::StatePacket;

// 並びは spec/menu.toml の選択肢と同じ。Game は「ふつう」（何も変えない）。
enum class Method : std::uint8_t { Game, Fall, Bury, Plant, Paste, Pick, Foot, Rock, Dig, Chop, Shake, FromTree, Count };
enum class Anim : std::uint8_t { None, Match, Pick, Pull, ScoopHit, ScoopDig, ScoopGet, AxeHit, AxeBounce, Foot, Shake, Escape, Count };

constexpr std::uint16_t Tree = 0x0026, LadenTree = 0x0071; // ふつうの木 / 物が落ちてくる木
struct MethodInfo {
    std::uint8_t kind; // マスの記録の種別（DropID）
    bool self;         // 記録ができると、演出が勝手に始まって終わる。確定させてはいけない
    std::uint8_t flags;
    bool tree;         // 前の物を木にする。木は演出の側が作るので、マスには置かない
    Anim match;
};
constexpr std::uint8_t FlagFelled = 0x20, FlagSide = 2;
constexpr MethodInfo Methods[] = {
    {0x0A, true, 0, false, Anim::None},             // ふつう（アニメだけを付ける時）
    {0x0A, true, 0, false, Anim::None},             // 落とす
    {0x0B, true, 0, false, Anim::None},             // 埋める。「方法に合わせる」の時は、埋める動きをゲームが始める
    {0x0C, true, 0, false, Anim::None},             // 植える
    {0x0D, true, 0, false, Anim::None},             // 貼る
    {0x01, false, 0, false, Anim::Pick},            // 拾う
    {0x07, false, 0, false, Anim::Foot},            // 足で埋める
    {0x12, false, 0, false, Anim::AxeBounce},       // 岩を砕く
    {0x13, false, 0, false, Anim::ScoopDig},        // 穴を掘る
    {0x0E, false, FlagFelled, true, Anim::AxeHit},  // 木を切る: 倒れた後に残る物が、置く物
    {0x09, false, 0, true, Anim::Shake},            // 木をゆする: 揺れ終わると、置く物に替わる
    {0x21, false, 0, false, Anim::Shake},           // 木から落とす: 置くマスの記録は、落ちてきた品が着くと終わる。確定させるのは、横に出す木の記録
};
static_assert(sizeof(Methods) / sizeof(Methods[0]) == unsigned(Method::Count));
constexpr const MethodInfo &InfoOf(Method method) { return Methods[unsigned(method)]; }
constexpr Anim Resolve(Method method, Anim anim) { return anim == Anim::Match ? InfoOf(method).match : anim; }

// アニメ = プレイヤーの状態。どれも、途中のコマか、抜ける時に、マスの記録を確定させる。
constexpr std::uint8_t States[] = {0, 0, 0x3D, 0x40, 0x4C, 0x4F, 0x50, 0x5A, 0x58, 0x5D, 0x6B, 0x61};
static_assert(sizeof(States) == unsigned(Anim::Count));
constexpr std::uint8_t StateOf(Anim anim) { return States[unsigned(anim)]; }
constexpr std::uint8_t StateIdle = 0x06, StatePockets = 0x16, StateBury = 0x52, StateBuryStart = 0x53;
// ここから始めてよい状態（立つ・歩く・走る・持ち物を見る・このアニメの続き）。座る・泳ぐ・乗り物などを途中で切らない。
constexpr bool CanStart(std::uint8_t state) {
    if ((state >= 5 && state <= 0x0E) || state == StatePockets) return true;
    for (const auto s : States) if (s && s == state) return true;
    return false;
}

// 空（0x7FFE）を置く時は、演出だけを出して、マスを空にする。置く物の絵を作る種別は、空だとゲームが止まるので、gohan が代わりに終わらせる。
// 相手のゲームは守れないので、その種別は知らせず、元の物を消した事だけを伝える。
constexpr bool IsEmpty(const ItemWord &item) { return (item.id & 0x7FFF) == ItemWord{}.id; }
constexpr ItemWord ApplyFlags(ItemWord item, int flags) {
    if (FlagsSpecified(flags) && !IsEmpty(item)) item.flags = std::uint16_t(flags);
    return item;
}
// ゲームの品の変換が済んだ後で、元の品を示すポインタに対応する頼みだけを扱う。
constexpr bool OverrideRequest(bool ready, bool inside, bool same_source, int kind, int flags) {
    return ready && !inside && same_source && FlagsSpecified(flags) && (kind == 0x0A || kind == 0x0C || kind == 0x10);
}
constexpr bool ShowsItem(Method method) {
    switch (method) {
    case Method::Pick: case Method::Foot: case Method::Dig: case Method::Chop: case Method::Shake: return false;
    default: return true;
    }
}

// 木を切る記録は、終わる時にマスごとの打数を書く。その表は村の内側の分しか無く、外側のマスだと表の外へ書いてしまう。
constexpr bool Allowed(Method method, Cell cell) {
    villager::HitCell hits{};
    return method != Method::Chop || villager::FindHits(cell, hits);
}

// 「木から落とす」の、木の側の記録。手でゆする種別にする（オノの種別は、木の打数の表まで書き替える）。
constexpr std::uint8_t KindShake = 0x09, FlagDropsItem = 2 << 2;
constexpr int Reach = 3; // 木から落ちる先は、縦横 3 マスまで
// 木から見た、落ちる先。0 は「落ちない」。
constexpr std::uint8_t FallTo(Cell tree, Cell target) {
    const int dx = target.x - tree.x, dy = target.y - tree.y;
    if (dx < -Reach || dx > Reach || dy < -Reach || dy > Reach || (!dx && !dy)) return 0;
    return std::uint8_t((dx + 4) | (dy + 4) << 4);
}

constexpr bool WithinReach(Cell a, Cell b) { return (a.x == b.x && a.y == b.y) || FallTo(a, b); }
// 木を出すマスの選び方。小さいほどよい。木が揺れ終わるまで、そのマスには置けないので、これから置くマスを避ける。
// later: 列で待っている品の行き先。feet: 足元へ落とす時に、ゲームが選ぶかもしれないマス（周りの 3×3）。empty: まだ何も無い。
constexpr int TreeRings = 2; // 自分から 2 マスまで。3×3 の外にも出せるので、足元へ落とす時に行き先をふさがない
constexpr int TreeCost(bool later, bool feet, bool empty) { return (later ? 4 : 0) + (feet ? 2 : 0) + (empty ? 1 : 0); }

struct AnimData {
    Cell cell;
    std::uint8_t kind;
    std::int16_t x, z;  // プレイヤーの位置（4 倍）
    ItemWord held;      // 今持っている道具。オノのアニメは、これをセーブに書く
};
// 状態の知らせの、状態ごとの中身。ほかの欄は、今の知らせの写しのままにする。
inline void FillState(StatePacket &packet, Anim anim, const AnimData &data) {
    auto *a = packet.args;
    const ItemWord empty;
    const std::int16_t at[2] = {data.x, data.z};
    const auto item = [&](unsigned offset, const ItemWord &word) { std::memcpy(a + offset, &word, 4); };
    const auto place = [&](unsigned offset) { std::memcpy(a + offset, at, 4); };
    packet.state = StateOf(anim);
    std::memset(a, 0, sizeof(packet.args));
    const auto x = std::uint8_t(data.cell.x), y = std::uint8_t(data.cell.y);
    switch (anim) {
    case Anim::Pick: // 品は持ち物へ入れられるので、空にする
        item(0, empty); a[4] = x; a[5] = y; a[7] = data.kind; place(9);
        break;
    case Anim::Pull:
        item(0, empty); a[4] = x; a[5] = y; place(6);
        break;
    case Anim::ScoopHit:
        a[0] = x; a[1] = y; a[2] = 1; a[3] = 1; place(4); // a[3]: 確定させる印
        break;
    case Anim::ScoopDig:
        a[0] = x; a[1] = y; item(2, empty); place(9);
        break;
    case Anim::ScoopGet:
        a[0] = x; a[1] = y; item(2, empty); a[8] = 1; place(9);
        break;
    case Anim::AxeHit:
        a[0] = x; a[1] = y; item(2, data.held);
        break;
    case Anim::AxeBounce:
        a[0] = x; a[1] = y; item(2, empty); place(6); a[14] = 1 | 8; // 8: 確定させる印
        break;
    case Anim::Foot:
    case Anim::Shake:
        a[0] = x; a[1] = y;
        break;
    case Anim::Escape: // 確定するマスは、中身でなくプレイヤーの位置から決まる。使わずに、置くマスは gohan が確定させる
    default: break;
    }
}

constexpr PlaceNotice MakeNotice(Method method, ItemWord from, ItemWord to, ItemWord show, std::uint8_t flags, unsigned player, std::uint8_t room, Cell cell) {
    return {from, to, show, std::uint8_t(InfoOf(method).kind << 2 | (player & 3)), std::uint8_t(villager::StageApply << 2), flags, {}, room,
            std::uint8_t(cell.x), std::uint8_t(cell.y), 0};
}

// ホストに頼まずに行ってよい種別: 足で埋める・落とす・埋める・植える・はる・穴を掘る・スコップで埋める。
// 「拾う」の仲間は、拾い終わるまで鍵を残す印が、こちらの知らせでは付かない。早く外れると、入れ替えて戻す品が消える。木は、落ちる品の分もホストに頼む作りなので入れない。
constexpr bool GrantsAlone(int kind) {
    for (const int allowed : {0x07, 0x0A, 0x0B, 0x0C, 0x0D, 0x13, 0x1C}) if (kind == allowed) return true;
    return false;
}
constexpr std::uint8_t StageMask = 0x3C, StageSpread = 7 << 2, StageLock = 8 << 2; // 記録の +13: 自分で行って全員へ送る段・鍵を掛ける段
// 「このマスに鍵を掛けた」の知らせ。ゲームではホストが送る。行い終わった知らせがホストに届くと、ホストが全員の鍵を外す。
constexpr PlaceNotice MakeLockNotice(unsigned player, std::uint8_t room, Cell cell) {
    return {{}, {}, {}, std::uint8_t(player & 3), StageLock, 0, {}, room, std::uint8_t(cell.x), std::uint8_t(cell.y), 0};
}
constexpr PlaceNotice MakeTreeNotice(ItemWord under, ItemWord show, std::uint8_t flags, std::uint8_t fall, unsigned player, std::uint8_t room, Cell tree) {
    return {{LadenTree, 0}, under, show, std::uint8_t(KindShake << 2 | (player & 3)), std::uint8_t(villager::StageApply << 2), flags, {fall, 0, 0}, room,
            std::uint8_t(tree.x), std::uint8_t(tree.y), 0};
}

struct Job {
    Cell cell;
    ItemWord item;
    Method method = Method::Game;
    Anim anim = Anim::None;
    std::uint8_t room = 0;
    Cell tree{-1, -1};                         // 「木から落とす」の木を出すマス。prepare が決める
    bool explicit_flags = false; // 頼んだ時点の指定。後で設定が変わっても品に付けた旗を保つ
    Cell Target() const { return method == Method::FromTree ? tree : cell; } // 確定させるマス
};

// 演出が使う、ゲームの置き場の空き。どれも数が決まっていて、続けて行うと埋まる。
struct Budget {
    unsigned emitters = 0; // 粒の組の空き（全部で 128）
    unsigned particles = 0; // 粒の空き（全部で 512）
    unsigned things = 0;   // マスの物の空き（全部で 550）
    unsigned commands = 0; // 上画面の命令の空き（バイト。1 面 614,400）
    unsigned trees = 0;    // 揺れる・倒れる木の空き（全部で 20）。足りないと木が出ず、マスの記録だけが残る
};
// 半分は、歩く時の土ぼこりや、ほかの人の動きのために残す。
constexpr bool Enough(const Budget &room) {
    return room.emitters >= 64 && room.particles >= 256 && room.things >= 100 && room.commands >= 0x96000 / 3 && room.trees >= 6;
}

// ゲームの側。
struct Port {
    Budget (*room)();                          // 置き場の空き
    unsigned (*room_left)();                   // マスの記録の空き
    bool (*prepare)(Job &);                    // 木を出すマスを決める。今は出せなければ false
    bool (*busy)(Cell);                        // そのマスの記録か鍵がある
    bool (*begin)(const Job &);                // 自分と相手の側に記録を作る
    void (*confirm)(Cell);                     // 自分の側の記録を確定させる
    bool (*start)(Anim, const Job &);          // 自分にアニメをさせる（相手へはゲームが伝える）
    void (*tell)(Cell);                        // 相手の側だけ、記録を確定させる
    void (*put)(const Job &);                  // 場所を移った時などに、品だけをマスに入れる
    std::uint8_t (*state)();                   // 自分の今の状態。いなければ 0
    bool (*pending)();                         // 自分の状態が、まだ確定させていない
    void (*idle)();                            // 立った状態に戻す
    bool (*pockets_open)();                    // 持ち物の画面が開いている
    void (*look_pockets)();                    // 持ち物を見る状態に戻す
    Cell (*own)();                             // 自分のいるマス
    void (*detach)();                          // 「穴から出る」を抜ける時に、自分のいるマスを確定させないようにする
    bool (*shared)();                          // 通信中
};

// 頼まれた物を、枠の空きを見ながら順に行う。アニメは、置くたびに始めから。
class Runner {
  public:
    static constexpr unsigned Queue = 512, PerFrame = 4, SharedPerFrame = 2;
    static constexpr unsigned Spare = 8;       // マスの記録を、ゲームのために空けておく数
    static constexpr unsigned AfterConfirm = 6; // アニメの確定が過ぎてから、自分で終わる演出を始めるまで
    static constexpr unsigned ShowTime = 20, TimeLimit = 300, BackLimit = 120, AfterDirt = 4, StuckLimit = 300;
    static constexpr unsigned LookAhead = 16;  // 1 フレームに、列の先頭から見る数
    explicit Runner(const Port &port) : port_(port) {}

    bool Animating() const { return anim_ != Anim::None; }
    // 今すぐ行う。行えなければ false（何もしていない）。
    bool Now(const Job &asked) {
        Job job = asked;
        if (!port_.prepare(job)) return false;
        if (port_.room_left() <= Spare || port_.busy(job.cell) || Taken(job.cell)) return false;
        const auto &info = InfoOf(job.method);
        Anim anim = Resolve(job.method, job.anim);
        // 相手の側では、「穴から出る」をやり直すたびに、自分のいるマスが確定する。そこで飛んでいる品を消さない。
        if (Leaping() && port_.busy(port_.own())) anim = Anim::None;
        // 自分で終わる演出は、アニメの後まで品を預かる。村の外では、場所を移った時に入れるマスが無いので、アニメを付けない。
        // アニメの途中なら、同じアニメを始めからやり直す。前の分は、前のアニメを抜ける時に確定する。
        // 預かっている品は、その確定が済んでから（始め直した後に）置く。先に置くと、確定が飛んでいる品を消す。
        if (anim != Anim::None && CanStart(port_.state()) && !(info.self && job.room)) {
            menu_ = menu_ || (port_.pockets_open() && port_.state() == StatePockets);
            back_frames_ = 0;
            if (anim == Anim::Escape) { // その場で動くだけ。置くマスは自分で確定させる
                if (!info.self && !port_.begin(job)) return false;
                const bool started = port_.start(anim, job);
                if (started) { Release(); Run(anim); }
                if (info.self) return port_.begin(job);
                port_.confirm(job.Target());
                // 自分のいるマスなら、相手の側はこのアニメを抜ける時に確定させる。
                if (port_.shared() && !(started && Same(port_.own(), job.Target()))) port_.tell(job.Target());
                return true;
            }
            if (info.self) { // 先に記録を作ると、アニメが飛んでいる途中の品を消してしまう
                if (port_.start(anim, job)) { Release(); Run(anim); waiting_ = job; has_waiting_ = true; return true; }
            } else {
                if (!port_.begin(job)) return false;
                if (port_.start(anim, job)) { Release(); Run(anim); }
                else { port_.confirm(job.Target()); if (port_.shared()) port_.tell(job.Target()); }
                return true;
            }
        }
        if (!port_.begin(job)) return false;
        if (!info.self) { port_.confirm(job.Target()); if (port_.shared()) port_.tell(job.Target()); }
        return true;
    }
    // 前の品のために、今は使えないマス。
    bool Taken(Cell cell) const { return (has_waiting_ && Same(waiting_.cell, cell)) || (Leaping() && Same(port_.own(), cell)); }
    // 順番を待って行う。いっぱいなら false。
    unsigned Waiting() const { return count_; }
    bool Add(const Job &job) {
        if (count_ == Queue) return false;
        queue_[(first_ + count_++) % Queue] = job;
        return true;
    }
    // まだ行っていない品。
    bool Planned(Cell cell, ItemWord &item) const {
        if (has_waiting_ && Same(waiting_.cell, cell)) { item = waiting_.item; return true; }
        for (unsigned i = 0; i < count_; ++i)
            if (const auto &job = queue_[(first_ + i) % Queue]; Same(job.cell, cell)) { item = job.item; return true; }
        return false;
    }
    void Forget(Cell cell) {
        if (has_waiting_ && Same(waiting_.cell, cell)) has_waiting_ = false;
        unsigned kept = 0;
        for (unsigned i = 0; i < count_; ++i)
            if (const auto job = queue_[(first_ + i) % Queue]; !Same(job.cell, cell)) queue_[(first_ + kept++) % Queue] = job;
        count_ = kept;
    }
    // room: 今いる場所。いなければ -1。
    void Step(int room) {
        if (room < 0) return;
        if (has_waiting_ && waiting_.room != room) { port_.put(waiting_); has_waiting_ = false; anim_ = Anim::None; }
        while (count_ && queue_[first_].room != room) port_.put(Pop());
        if (Animating()) StepAnim();
        if (!Animating() && menu_) StepBack();
        const unsigned limit = port_.shared() ? SharedPerFrame : PerFrame;
        const unsigned most = count_ < LookAhead ? count_ : LookAhead;
        unsigned started = 0;
        for (unsigned i = 0; i < most && started < limit; ++i) {
            // 置き場が半分ほど埋まっていれば、前の演出が消えるのを待つ。
            if (port_.room_left() <= Spare || !Enough(port_.room())) break;
            // 使っているマス（前の品が飛んでいる・木を出している）は後へ回す。そこへ直に置くと、ゲームが動いている物を消し、
            // 終わりの合図が来なくなって、マスの記録が残り続ける。
            const Job job = Pop();
            if (Now(job)) ++started;
            else Add(job);
        }
        if (started || !count_) stuck_ = 0;
        else if (++stuck_ > StuckLimit) { // いつまでも空かない時は、演出なしで入れて先へ進む
            port_.put(Pop());
            stuck_ = 0;
        }
    }
    // やめる時。まだの品は、演出なしで入れる。
    void Flush() {
        if (has_waiting_) port_.put(waiting_);
        has_waiting_ = false;
        while (count_) port_.put(Pop());
        anim_ = Anim::None;
    }

  private:
    static bool Same(Cell a, Cell b) { return a.x == b.x && a.y == b.y; }
    bool Leaping() const { return anim_ == Anim::Escape && port_.shared(); }
    void Run(Anim anim) { anim_ = anim; frames_ = confirmed_ = 0; }
    Job Pop() { const Job job = queue_[first_]; first_ = (first_ + 1) % Queue; --count_; return job; }
    void Release() {
        if (!has_waiting_) return;
        if (!port_.room_left() || port_.busy(waiting_.cell) || !port_.begin(waiting_)) port_.put(waiting_);
        has_waiting_ = false;
    }
    void StepAnim() {
        ++frames_;
        const auto state = port_.state();
        if (state == StateOf(anim_) && frames_ < TimeLimit) {
            if (port_.pending()) return;
            ++confirmed_;
            // 土の粒は、始めのコマに、自分のいるマスから出る。出た後に切り離す。
            if (anim_ == Anim::Escape && confirmed_ == AfterDirt) port_.detach();
            if (confirmed_ >= AfterConfirm) Release();
            // 掘り出すアニメは、そのままだと品をしまう動きへ進み、持ち物に触る。
            if (anim_ == Anim::ScoopGet && confirmed_ >= ShowTime) port_.idle();
            return;
        }
        Release();
        anim_ = Anim::None;
    }
    // 持ち物の画面が開いたままなら、持ち物を見ている状態に戻す。閉じていたら、ゲームに任せる。
    // 道具を持っていると、アニメの後に別の状態を挟んでから立った状態になる事がある。
    void StepBack() {
        const auto state = port_.state();
        if (!port_.pockets_open() || state == StatePockets || ++back_frames_ > BackLimit) menu_ = false;
        else if (state == StateIdle) { port_.look_pockets(); menu_ = false; }
    }

    const Port &port_;
    Job queue_[Queue]{};
    Job waiting_{};
    unsigned first_ = 0, count_ = 0, frames_ = 0, confirmed_ = 0, back_frames_ = 0, stuck_ = 0;
    Anim anim_ = Anim::None;
    bool has_waiting_ = false, menu_ = false;
};
} // namespace gohan::game::drop
