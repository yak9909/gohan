#pragma once
#include <cstdint>

// 持ち替えの時に、使うモデルを SD から読む順番と待ち方。読むのも中身を持つのも呼び手で、ここは状態だけ。PC で試験する。
// ゲームは、読み終わるまで毎フレーム聞き直す。答えが Wait の間は「まだ」と返す。読むのは一度に 1 つ。
namespace gohan::game::item_model {
class Fetch {
  public:
    static constexpr std::uint64_t KeepMs = 500;    // 読んだ中身を持っておく時間。同じ物を何人かが続けて使う時のため
    static constexpr std::uint64_t GiveUpMs = 3000; // 読めないまま待たせる上限
    static constexpr std::uint64_t LapseMs = 1000;  // 聞かれなくなったら、待ち始めの時刻を忘れる
    enum class Answer {
        Wait,  // まだ
        Read,  // 読み込みを頼む。前の中身は捨てる。頼めなければ Refused を呼んで、まだと返す
        Have,  // 中身が使える
        Failed // 読めなかった。元のモデルにする
    };
    Answer Ask(std::uint16_t id, std::uint64_t now) {
        if (stage_ == Stage::Ready) {
            if (id == id_) {
                if (ok_) { used_ = true; return Answer::Have; }
                stage_ = Stage::Idle;
                return Answer::Failed;
            }
            if (!used_ && now - at_ < KeepMs) return Answer::Wait; // 頼んだ人がまだ受け取っていない
            stage_ = Stage::Idle;
        }
        if (!waiting_ || now - last_ > LapseMs) { waiting_ = true; since_ = now; }
        last_ = now;
        if (now - since_ > GiveUpMs) {
            if (stage_ == Stage::Idle) waiting_ = false;
            return Answer::Failed;
        }
        if (stage_ == Stage::Reading) return Answer::Wait;
        id_ = id;
        stage_ = Stage::Reading;
        return Answer::Read;
    }
    void Refused() { stage_ = Stage::Idle; }
    // 読み終わった。current: 頼んだ後にモデルの組が替わっていない。戻り値は、中身を持っておくか。
    bool Arrive(bool ok, bool current, std::uint64_t now) {
        waiting_ = used_ = false;
        ok_ = ok;
        at_ = now;
        stage_ = current ? Stage::Ready : Stage::Idle;
        return current && ok;
    }
    // 持っておく時間が過ぎた時に 1 度だけ真。中身を捨てる。
    bool Expire(std::uint64_t now) {
        if (stage_ != Stage::Ready || now - at_ < KeepMs) return false;
        stage_ = Stage::Idle;
        return true;
    }
    void Renew() { if (stage_ == Stage::Ready) stage_ = Stage::Idle; } // モデルの組を替えた。中身も捨てる
  private:
    enum class Stage : std::uint8_t { Idle, Reading, Ready };
    Stage stage_ = Stage::Idle;
    std::uint16_t id_ = 0;
    bool ok_ = false, used_ = false, waiting_ = false;
    std::uint64_t at_ = 0, since_ = 0, last_ = 0;
};
} // namespace gohan::game::item_model
