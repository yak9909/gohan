#pragma once
#include <cstdint>

// 持ち物から「どれを捨てる？」の画面へ移り、選んで戻るまでの段取り。ゲームに触らず、PC で試験する。
namespace gohan::game::pocket_discard {
enum class Phase : std::uint8_t { Off, Opening, Choosing, Returning };
struct Seen {
    bool asked = false;    // 画面を移る命令が、まだ読まれていない
    bool screen = false;   // 何かの画面が出ている（作りかけも含む）
    bool deciding = false; // 選ぶ画面が結果を待っている
    bool chosen = false;   // 決定で終わった
    bool leaving = false;  // メニュー全体を閉じている
    bool pocket = false;   // 持ち物の画面が、入力を待つ所まで戻った
};
enum class Do : std::uint8_t {
    None,
    Restore, // 開く時だけの書き替えを戻す
    Return,  // 持ち物へ戻す命令を出す（取消）
    Take,    // 選んだ枠を控えて、持ち物へ戻す命令を出す
    Throw,   // 控えた枠を空にする
    Quit,    // 何も捨てずに終わる（Restore も兼ねる）
};
class Flow {
  public:
    static constexpr unsigned OpenWait = 600, ReturnWait = 600; // フレーム。画面が来ない時にあきらめるまで
    Phase Now() const { return phase_; }
    void Start() { *this = Flow{}; phase_ = Phase::Opening; }
    Do Step(const Seen &s) {
        if (phase_ == Phase::Off) return Do::None;
        ++frames_;
        if (phase_ == Phase::Opening) {
            if (s.asked) return frames_ > OpenWait || (s.leaving && frames_ > LeaveGrace) ? End() : Do::None;
            if (!restored_) { restored_ = true; frames_ = 0; return Do::Restore; }
            if (s.screen && s.deciding) Enter(Phase::Choosing);
            else if (frames_ > OpenWait) return End();
            return Do::None;
        }
        if (phase_ == Phase::Choosing) {
            if (s.deciding && s.screen) return Do::None;
            if (s.leaving || !s.screen) return End(); // 選ぶ画面から、メニューごと閉じた
            Enter(Phase::Returning);
            taken_ = s.chosen;
            return taken_ ? Do::Take : Do::Return;
        }
        if (s.pocket) {
            const bool taken = taken_;
            phase_ = Phase::Off;
            return taken ? Do::Throw : Do::Quit;
        }
        return frames_ > ReturnWait ? End() : Do::None;
    }

  private:
    static constexpr unsigned LeaveGrace = 60; // 持ち物の画面を閉じる間も「閉じている」に見える
    void Enter(Phase next) { phase_ = next; frames_ = 0; }
    Do End() { phase_ = Phase::Off; return Do::Quit; }
    Phase phase_ = Phase::Off;
    unsigned frames_ = 0;
    bool restored_ = false, taken_ = false;
};
} // namespace gohan::game::pocket_discard
