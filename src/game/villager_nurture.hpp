#pragma once
#include "game/villager_plan.hpp"

// 育つ物を、置くのでなく、種や苗から育てて見せる手順と、その物の起源の計算。ゲームの呼び出しは差し替えられるので PC で試験する。
namespace gohan::game::villager {
enum class Answer { Waiting, Refused, Accepted };

// 野外の物の表の、使う欄。
struct Species {
    std::uint16_t next = 0;       // 次の成長段階。0 = 無し
    std::uint16_t fruit = 0x7FFE; // その木の実
    std::uint8_t kind = 0;        // 物の区分
};
struct Growth {
    bool known = false; // 起源が分かる
    bool later = false; // 埋めて出る最初の段階より後
    ItemWord first, origin, show; // 最初の段階 / 起源の品 / 穴へ飛ばす時の見た目
};
// read(番号) は表の行を返す。
template <class Read> constexpr Growth GrowthOf(ItemWord goal, Read read) {
    constexpr unsigned Wilted = 19, Cedar = 7, Bamboo = 26, BushShoot = 22, None = 0x7FFE;
    const unsigned id = goal.id & 0x7FFF;
    if (!id || id > 0xFD || (goal.flags & 0x8000) || read(id).kind == Wilted) return {}; // 埋まっている物と枯れた花は、そのまま置く
    // 実や蜂の巣などが付いた木は、付いていない木から。
    unsigned root = id >= 0x71 && id <= 0x75 ? 0x26 : id >= 0x76 && id <= 0x7B ? 0x2B : id;
    while (root > 1 && read(root - 1).next == root) --root; // 成長の段の番号は続いている
    const Species species = read(root);
    unsigned origin = 0, show = 0;
    if (species.next) { // 最初の段
        if (species.fruit != None) {
            const bool perfect = (goal.flags & 8) && species.fruit <= 0x2005; // 特産の、できのいい実
            origin = species.fruit + (perfect ? 0xD : 0);
        } else if (species.kind == Cedar) { origin = 0x202D; show = 0x3415; }
        else if (species.kind == Bamboo) origin = 0x200D;
        else if (species.kind == BushShoot) { origin = 0x202E + (root - 0x80) / 3; show = 0x3416; }
        else if (root == 0x22) { origin = 0x202C; show = 0x3414; }
        else if (root == 0x6C) origin = 0x20CD; // お金
    } else if (root >= 0x9F && root <= 0xC7) { origin = 0x2038 + root - 0x9F; show = 0x3413; } // 花は 1 段だけ
    if (!origin) return {};
    Growth growth;
    growth.known = true;
    growth.later = root != id;
    growth.first = growth.later ? ItemWord{std::uint16_t(root), std::uint16_t(goal.flags & 8)} : goal;
    growth.origin = {std::uint16_t(origin), 0};
    growth.show = {std::uint16_t(show ? show : origin), 0};
    return growth;
}

struct NurturePort {
    enum class Tool { None, Scoop, Can };
    void (*hold)(Tool tool); // 持ち替える。None = 元の物へ戻す
    bool (*held)();
    void (*face)(Cell cell);
    bool (*faced)();
    void (*swing)();
    void (*dig)();
    void (*dig_effects)(Cell cell);  // 掘る動きの間、毎フレーム
    bool (*dig_impact)();
    bool (*open)(Cell cell);         // 穴を掘る。掘れなければ false
    bool (*opened)(Cell cell);       // 穴ができた
    void (*think)();
    void (*toss)(Cell cell);         // 起源の品を穴へ飛ばす
    void (*cover)();                 // 埋める動き
    void (*cover_effects)(Cell cell);
    bool (*cover_impact)();
    void (*close)(Cell cell);        // 穴を閉じ始める
    void (*pour)(Cell cell);         // 水をやり始める
    void (*pouring)();               // 水をやる間、毎フレーム
    void (*poured)();
    bool (*played)();                // 頼んだ動きが済んだ
    bool (*clear)(Cell cell);        // 最初の段階の物を消す。まだ消せなければ false
    Answer (*ask)(Cell cell, bool goal); // 植える時の出方で置くと頼む。goal = 目的の物、でなければ最初の段階
    Answer (*answer)();
};
class Nurture {
  public:
    using Tool = NurturePort::Tool;
    enum class State { Idle, Scoop, Face, Swing, Dig, Open, Think, Toss, Cover, Can, Pour, Clear, Grow, Rest, PutAway, Done, NoHole, Failed };
    static constexpr unsigned ThinkFrames = 90, CloseFrames = 34, RestFrames = 30, WaitLimit = 300;

    void Begin(Cell cell, bool later) { *this = {}; cell_ = cell; later_ = later; }
    void Cancel() { *this = {}; }
    State Get() const { return state_; }
    bool Busy() const { return state_ < State::Done; }
    bool Pouring() const { return state_ == State::Pour; }

    // 住民の更新の中で毎フレーム 1 回。
    State Step(const NurturePort &port) {
        if (!Busy()) return state_;
        ++wait_;
        const bool late = wait_ > WaitLimit;
        switch (state_) {
        case State::Idle: port.hold(Tool::Scoop); Go(State::Scoop); break;
        case State::Scoop:
            if (port.held()) { port.face(cell_); Go(State::Face); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Face:
            if (port.faced()) { port.swing(); Go(State::Swing); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Swing:
            if (port.played()) { port.dig(); Go(State::Dig); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Dig: {
            const bool over = port.played();
            port.dig_effects(cell_);
            if (!struck_ && (over || port.dig_impact())) { // コマを見逃しても、必ず 1 回だけ掘る
                struck_ = true;
                if (!port.open(cell_)) { Finish(port, State::NoHole); break; }
            }
            if (over) Go(State::Open);
            else if (late) Finish(port, State::Failed);
            break;
        }
        case State::Open:
            if (port.opened(cell_)) { port.think(); Go(State::Think); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Think:
            if (wait_ < ThinkFrames) break;
            if (!port.opened(cell_)) { Finish(port, State::Failed); break; } // 考えている間に、誰かが埋めた
            port.toss(cell_); // 飛んでいる間に、もう埋める動きを始めている
            port.swing();
            Go(State::Toss);
            break;
        case State::Toss:
            if (port.played()) { port.cover(); struck_ = false; Go(State::Cover); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Cover: {
            const bool over = port.played();
            port.cover_effects(cell_);
            if (struck_) ++closing_;
            else if (over || port.cover_impact()) { struck_ = true; port.close(cell_); }
            if (closing_ >= CloseFrames && !Place(port, false)) break; // 穴が閉じ終わった所で生える。動きはまだ続いている
            if (over && placed_) Go(later_ ? State::Can : State::Rest);
            else if (late) Finish(port, State::Failed);
            break;
        }
        case State::Can:
            if (wait_ == 1) port.hold(Tool::Can);
            else if (port.held()) { port.pour(cell_); Go(State::Pour); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Pour:
            if (port.played() || late) { port.poured(); Go(State::Clear); }
            else port.pouring();
            break;
        case State::Clear: // 消すのと同じフレームで、目的の物を頼む
            if (port.clear(cell_)) { Go(State::Grow); Place(port, true); }
            else if (late) Finish(port, State::Failed);
            break;
        case State::Grow:
            if (Place(port, true)) Go(State::Rest);
            break;
        case State::Rest:
            if (wait_ >= RestFrames) Finish(port, State::Done);
            break;
        case State::PutAway:
            if (port.held() || late) state_ = result_;
            break;
        default: break;
        }
        return state_;
    }

  private:
    void Go(State state) { state_ = state; wait_ = closing_ = 0; asked_ = placed_ = false; }
    // 置けたら true。断られた時と時間切れは、ここで終わりにする。
    bool Place(const NurturePort &port, bool goal) {
        if (placed_) return true;
        const auto answer = asked_ ? port.answer() : port.ask(cell_, goal);
        if (answer == Answer::Accepted) {
            placed_ = asked_;
            asked_ = true;
        } else if (answer == Answer::Refused || wait_ > WaitLimit) Finish(port, State::Failed);
        return placed_;
    }
    void Finish(const NurturePort &port, State result) {
        port.hold(Tool::None);
        result_ = result;
        Go(State::PutAway);
    }
    State state_ = State::Idle, result_ = State::Idle;
    Cell cell_;
    unsigned wait_ = 0, closing_ = 0;
    bool later_ = false, struck_ = false, asked_ = false, placed_ = false;
};
} // namespace gohan::game::villager
