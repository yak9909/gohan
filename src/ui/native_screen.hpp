#pragma once
#include "ui/bottom_screen_panel.hpp"

// ゲーム自身の画面（時刻の設定の窓など）を下画面に開く手順。
// 下画面の持ち主になり、地図とタブが隠れたら開く要求を 1 回だけ出し、ゲームのメニューが空に戻ったら持ち主を返す
// （その後の地図・タブの入場はゲームと貸し出しの戻しに任せる）。資源は持たない。
// 部屋が変われば何も言わずにやめる（下画面はゲームが作り直す）。地図が隠れるまでの上限は約 3 秒。
// ゲームのフレームから呼ぶ。
namespace gohan::ui {
class NativeScreen {
  public:
    struct Native {
        bool (*request)(); // 開く要求。受理されなければ false
        bool (*idle)();    // ゲームのメニューが空で待機している（閉じ終わった）
    };
    enum class Event { None, Finished, Failed, Abandoned };
    static constexpr unsigned WaitLimit = 180;
    NativeScreen(std::uint32_t owner, PanelLease lease) : owner_(owner), lease_(lease) {}
    bool Busy() const { return phase_ != Phase::Idle || releasing_; }
    // 持ち主になって待ち始める。使用中・貸し出しを頼めない時は false。
    bool Begin(Native native, std::uint32_t room) {
        if (Busy() || !lease_.acquire(owner_, false)) return false;
        native_ = native; room_ = room; frames_ = 0; phase_ = Phase::Waiting;
        return true;
    }
    // allowed: 開いてよい条件（要求を出す前だけ見る。出した後は閉じるのを見届ける）。
    Event Step(const LeaseStatus &status, std::uint32_t room, bool allowed) {
        if (releasing_ && lease_.release(owner_) && lease_.returned(owner_)) releasing_ = false;
        if (phase_ == Phase::Idle) return Event::None;
        if (room != room_) return Finish(Event::Abandoned);
        if (phase_ == Phase::Waiting) {
            if (!allowed || ++frames_ > WaitLimit) return Finish(Event::Failed);
            if (!status.hidden) return Event::None;
            // 地図とタブが隠れてから要求する。受理された要求は出し直さない。
            if (!native_.request()) return Finish(Event::Failed);
            phase_ = Phase::Requested;
            return Event::None;
        }
        return native_.idle() ? Finish(Event::Finished) : Event::None;
    }
  private:
    enum class Phase { Idle, Waiting, Requested };
    Event Finish(Event e) {
        phase_ = Phase::Idle;
        releasing_ = !(lease_.release(owner_) && lease_.returned(owner_));
        return e;
    }
    std::uint32_t owner_;
    PanelLease lease_;
    Native native_{};
    Phase phase_ = Phase::Idle;
    std::uint32_t room_ = 0;
    unsigned frames_ = 0;
    bool releasing_ = false;
};
} // namespace gohan::ui
