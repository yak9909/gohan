#pragma once
#include "game/heap.hpp"
#include "game/lyt/group_anim.hpp"
#include "game/page_slider.hpp"
#include "game/room_icons.hpp"
#include "game/room_items.hpp"

// 家具リストの部品: 押せるボタンと、開いている窓 1 枚（上段のタブ・小分類・品の格子・名前の吹き出し）。
// いつ開くか・品を決めた後どうするかは room_catalog が持つ。全部ゲームのスレッドから。
namespace gohan::game::room_catalog {
struct Rect {
    float left, top, right, bottom;
    bool Has(float x, float y, float shift = 0) const { return x >= left + shift && x < right + shift && y >= top && y < bottom; }
};

// 触れる・離す・選ばれているの動きを持つボタン。動きは初めて要る時に読む。
class Button {
  public:
    enum Motion { Touch, TouchOk, Select, SelectOk, Loop, Motions };
    // release: 使い終わった動きをすぐ返す（窓の中の数の多いボタン）。
    void Setup(lyt::Arc &, lyt::ArcLayout &, const char *prefix, const char *node, bool loops, bool release);
    const char *Node() const { return node_; }
    void Press();
    void Decide();
    void Selected(bool tab);                         // 選ばれている見た目。tab は光が流れる
    void Unselect(bool keep_selected, bool loop_after); // 押した見た目を逆に動かして戻す
    void Rest();                                     // 素の見た目へすぐ戻す
    void PlayLoop() { Play(Loop, false); }
    void PlayTouchOk() { Play(TouchOk, false); }
    void Step();
    void Reset();
  private:
    bool Play(Motion, bool last);
    void Stop(Motion);
    void StopAll();
    lyt::Arc *arc_ = nullptr;
    lyt::ArcLayout *layout_ = nullptr;
    const char *prefix_ = nullptr;
    char node_[8]{};
    bool loops_ = false, release_ = false;
    bool returning_ = false, keep_selected_ = false, loop_after_ = false;
    lyt::GroupAnim motion_[Motions];
};

enum class Fault { None, Layout, Memory };
enum class Hit { None, Top, Tab, Kind, Back, Cell, Grid };
struct Spot { // 窓ごとに覚えておく見ていた所
    unsigned tab = 0;
    float position = 0;
    bool valid = false;
};

class Window {
  public:
    static constexpr unsigned Cells = room_items::PerPage, MaxTabs = 4, MaxKinds = 10;
    static const char *ArcName(room_items::Window);
    Window(const room_items::Table &table, RoomIcons &icons, room_items::Window kind) : table_(table), icons_(icons), kind_(kind) {}
    ~Window();
    // 失敗したら壊すこと。file は写した後は要らない。
    Fault Build(const core::files::Buffer &file, const Spot &spot, unsigned now);
    bool HeapLeft() const; // ゲームの使う空きが残っているか

    Hit Test(float x, float y, unsigned &index) const;
    Button *At(Hit, unsigned index);
    const room_items::Item *ItemAt(unsigned cell) const; // 3 枚 × 15 の通し番号
    unsigned TabIndex() const { return tab_; }
    int Kind() const { return kind_index_; }
    Spot Remember() const { return {tab_, slider_.Position(), true}; }
    PageSlider &Slider() { return slider_; }

    void SelectTab(unsigned tab);
    void SelectKind(unsigned kind);
    bool FollowPage(); // 今のページに合わせて小分類とページの数字を直す。小分類が替わったら true
    void ShowName(unsigned cell);
    void HideName();
    void Close(bool at_once); // 閉じる動きを始める。at_once ならすぐ終わりの形に
    bool Opened() const { return in_.Done() && grid_in_.Done(); }
    bool Closed() const { return out_.Done() && grid_out_.Done(); }
    void UpdateGrid(unsigned now); // 3 枚の枠の位置と、見えるマスの絵
    void StepMotions();
    void Draw();
    void Detach();
  private:
    const room_items::Tab *Tab() const { return table_.Find(kind_, tab_); }
    float Shift(unsigned frame) const;
    const room_items::Table &table_;
    RoomIcons &icons_;
    room_items::Window kind_;
    heap::TailBlock icon_memory_; // 先に宣言した物が後で返る
    lyt::Arc arc_;
    lyt::ArcLayout frame_, grid_, name_;
    lyt::GroupAnim in_, out_, loop_, kinds_, grid_in_, grid_out_, grid_kinds_, name_in_, name_out_;
    Button tabs_[MaxTabs], kind_buttons_[MaxKinds], back_, cells_[PageSlider::Frames][Cells];
    unsigned tab_count_ = 0, kind_count_ = 0, tab_ = MaxTabs;
    int kind_index_ = -1;
    bool closing_ = false, name_shown_ = false;
    PageSlider slider_;
    generated::NwLytPane *page_pane_[PageSlider::Frames]{}, *cell_pane_[PageSlider::Frames][Cells]{};
    generated::NwLytPicture *cell_icon_[PageSlider::Frames][Cells]{};
    float page_x_[PageSlider::Frames]{}, page_y_[PageSlider::Frames]{};
    // 絵の枠の持ち主（通し番号のマス、-1 = 空き）、絵の番号、貼り終えたか、隠した時のフレーム。
    struct Slot { int cell = -1; std::uint16_t icon = 0; bool shown = false; unsigned retired = 0; } slots_[RoomIcons::Slots];
};
} // namespace gohan::game::room_catalog
