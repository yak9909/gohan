#pragma once
#include "core/files.hpp"
#include "game/lyt/group_anim.hpp"

// ハッピーホームデザイナーのゴミ箱の部品（SD の common/hhd_decorate.arc）。
// 組み立て・アニメ・置き場所だけを持つ。何を捨てるか・いつ出すかは使う側が決める。ゲームのスレッドで触る。
namespace gohan::game {
// arc のファイル。持ち物と模様替えのゴミ箱が同じ物を使う。
class TrashFile {
  public:
    enum class State { Idle, Loading, Ready, Failed };
    void Request(); // 読んでいなければ読み始める（失敗した後に呼ぶと読み直す）
    void Poll();    // 毎フレーム
    State GetState() const { return state_; }
    const core::files::Buffer &Data() const { return data_; }
  private:
    core::files::AsyncLoad load_;
    core::files::Buffer data_;
    State state_ = State::Idle;
    bool started_ = false;
};
TrashFile &SharedTrashFile();

class HhdTrash {
  public:
    // 出る・退く・上に来た・外れた・捨てた。
    enum class Motion { In, Out, On, Off, Ok };
    // 組むのに要る空きがあるか。
    static bool HasRoom(const core::files::Buffer &file);
    // 組んで出るアニメを結ぶ。失敗したら Reset すること。
    bool Build(const core::files::Buffer &file, std::uint8_t priority);
    bool Ready() const { return ready_; }
    bool Touched() { return layout_.Node() != nullptr || arc_.Ready(); }
    void Play(Motion);
    Motion Current() const { return current_; }
    bool Done() const { return motions_[int(current_)].Done(); }
    // アニメを 1 フレーム進める。結んでいる動きがまだ途中なら true。
    bool Step();
    // 当たりのペインの中心を (x, y) に置く。
    bool Center(float x, float y);
    void Draw() { layout_.Commit(1); }
    void Detach() { layout_.Detach(); }
    void Reset(); // 描くのをやめて数フレーム後に呼ぶ。
    generated::NwLytPane *HitPane() { return hit_; }
    lyt::Arc &Arc() { return arc_; }
    lyt::ArcLayout &Layout() { return layout_; }
  private:
    lyt::Arc arc_;
    lyt::ArcLayout layout_;
    lyt::GroupAnim motions_[5], loop_;
    generated::NwLytPane *hit_ = nullptr, *position_ = nullptr;
    Motion current_ = Motion::In;
    bool ready_ = false;
};
} // namespace gohan::game
