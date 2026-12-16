#pragma once

// 横に並んだページの送り。指で引いた所で止まり（ページへは吸着しない）、勢いが残れば滑る。L/R は 1 ページずつ。
// ページの絵は 3 枚の枠を使い回す。画面の部品に触れない計算だけ。
namespace gohan::game {
class PageSlider {
  public:
    static constexpr int Frames = 3;
    // position は全体の位置（0 〜 −幅×(ページ数−1)）。
    void Reset(float width, int pages, float position);
    void Restore(float position); // 範囲へ収めて止める
    void TouchStart(float x);
    bool TouchMove(float x); // 引き始めていれば true
    void TouchEnd();
    bool RequestStep(bool previous); // 受け付けたら true（止まっている時だけ、端では断る）
    void Step();                     // 毎フレーム
    int Current() const { return page_[center_]; }
    int Page(int frame) const { return page_[frame]; } // 範囲の外の番号もある
    bool Visible(int frame) const { return page_[frame] >= 0 && page_[frame] < pages_; }
    float X(int frame) const { return x_[frame]; } // 枠の位置
    float Position() const { return position_; }
  private:
    enum class State { Wait, Drag, Coast, Slide };
    float Move(float delta); // 実際に動いた量
    void Place();
    State state_ = State::Wait;
    float width_ = 1, position_ = 0, moved_ = 0, target_ = 0;
    float x_[Frames]{};
    int page_[Frames]{}, pages_ = 1, center_ = 0;
    bool touching_ = false;
    float start_x_ = 0, last_x_ = 0, travelled_ = 0, velocity_ = 0;
};
} // namespace gohan::game
