#pragma once
#include "core/input_block.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

// チャットからクローゼット（検索の結果を出すゲームの収納の画面）を開き、閉じたらチャットへ戻す段。
// 段は 8 つ: 止まり → 始め → チャット待ち → 地図待ち → 要求済み → 表示 → 戻り → チャットの開き直し。
// 下画面は貸し出しの持ち主になって隠す（チャットが開いていれば貸し出しが閉じる）。戻る時は隠したまま
// チャットを開き直し、入力待ちになったら下画面を戻さずに手渡す。ゲームを呼ぶ所は表で受ける（PC で試験する）。
// ゲームのフレームから呼ぶ。
namespace gohan::features::chat {
struct ClosetNative {
    bool (*wired)();
    std::uint32_t (*room)();
    void *(*manager)();
    bool (*player_ready)();
    bool (*chat_open)();
    bool (*only_chat)(void *manager);
    bool (*chat_gone)(void *manager);
    void (*arm)(std::uint32_t room);
    void (*disarm)();
    bool (*request_open)();
    std::uint8_t (*menu_state)();
    bool (*present)();
    bool (*take_gone)();
    unsigned (*build_step)();
    bool (*take_alloc_failed)();
    void (*request_close)();
    void (*set_items)(std::vector<std::uint32_t> &&, unsigned);
    void (*clear_items)();
    void (*shift_pages)(unsigned before, unsigned after);
    void (*signal_close)();
    void (*clear_menu_flags)();
    bool (*reopen_chat)(void *manager);
    bool (*chat_waiting)(void *manager);
    void (*wait_chat_end)(void *manager);
    // 下画面の貸し出し。
    bool (*acquire)(std::uint32_t owner, bool over_chat);
    bool (*release)(std::uint32_t owner);
    bool (*returned)(std::uint32_t owner);
    bool (*hand_over)(std::uint32_t owner);
};

// 十字のページ送り: 押した時に 1 ページ、200 ms 押し続けで連続、続く 1,500 ms で 200 ms から 50 ms ごとへ加速。
class PageRepeat {
  public:
    // direction: -1 前、1 次、0 離した。送る向き（送らなければ 0）を返す。
    int Step(int direction, std::uint32_t now) {
        if (direction != direction_) {
            direction_ = direction; start_ = now; next_ = now + First;
            return direction;
        }
        if (!direction || static_cast<std::int32_t>(now - next_) < 0) return 0;
        const std::uint32_t elapsed = std::min<std::uint32_t>(now - start_ - First, Ramp);
        next_ = now + First - (First - Last) * elapsed / Ramp;
        return direction;
    }
    void Reset() { direction_ = 0; }
  private:
    static constexpr std::uint32_t First = 200, Last = 50, Ramp = 1500;
    int direction_ = 0;
    std::uint32_t start_ = 0, next_ = 0;
};

class ClosetSession {
  public:
    enum class Phase { Off, Starting, WaitChat, WaitField, Requested, Live, Returning, ReopeningChat };
    struct Input {
        std::uint16_t buttons = 0; // ui::input::button の並び（入力の止めの部品と同じ）
        bool menu_visible = false; // gohan のメニューが出ている
        std::uint32_t now = 0;     // ミリ秒
    };
    struct Output {
        core::input_block::Mask block = 0;
        const char *error = nullptr;
    };
    static constexpr unsigned WaitLimit = 180, LoadLimit = 600;
    static constexpr std::uint16_t ButtonB = 1u << 9, DPadUp = 1u << 4, DPadDown = 1u << 5, DPadLeft = 1u << 6,
                                   DPadRight = 1u << 7;

    ClosetSession(std::uint32_t owner, const ClosetNative &native) : owner_(owner), n_(native) {}
    bool Busy() const { return phase_ != Phase::Off; }
    Phase Current() const { return phase_; }
    // 始める。使えなければ誤りの文。list_in_use: 別の一覧（チャットの上の一覧）が出ている。
    const char *Begin(bool list_in_use) {
        if (Busy() || list_in_use) return "別の一覧を使用中です。";
        if (!n_.wired()) return "この版のクローゼット処理を確認できません。";
        close_ = false; return_chat_ = true; cancel_released_ = false; before_ = after_ = 0;
        repeat_.Reset();
        n_.clear_items();
        // 初めは空の 1 枠（検索が終わるまで）。
        n_.set_items(std::vector<std::uint32_t>(10, Empty), 0);
        phase_ = Phase::Starting;
        return nullptr;
    }
    // 検索の結果を渡す（10 枠ごとに空で埋める）。initial は初めに出す品の位置。
    bool Publish(std::vector<std::uint32_t> items, std::size_t initial) {
        if (!Busy() || items.empty() || items.size() > MaxItems || initial >= items.size()) return false;
        items.resize((items.size() + 9) / 10 * 10, Empty);
        n_.set_items(std::move(items), unsigned(initial));
        return true;
    }
    void Close() {
        if (!Busy()) return;
        close_ = true;
        n_.request_close();
    }
    // 毎フレーム。status は貸し出しの今の状態。
    Output Step(const Input &in, const ui::LeaseStatus &status) {
        namespace group = core::input_block::group;
        Output out;
        error_ = nullptr;
        if (pending_release_) ReleaseHold();
        // 閉じた時に押していたボタンは、離すまでゲーム（開き直したチャット）へ渡さない。
        return_keys_ &= in.buttons;
        if (return_keys_) out.block |= group::Everything;
        last_keys_ = in.buttons;
        if (!Busy()) return out;
        if (BlocksInput()) out.block |= group::Everything;
        if (phase_ != Phase::Live || in.menu_visible || BlocksInput()) repeat_.Reset();
        else {
            out.block |= group::DPad;
            const int direction = (in.buttons & (DPadUp | DPadLeft)) ? -1 : (in.buttons & (DPadDown | DPadRight)) ? 1 : 0;
            const int step = repeat_.Step(direction, in.now);
            if (step < 0) ++before_;
            if (step > 0) ++after_;
        }
        // B: 一度離してから押すと、開く途中（表示・戻りの段より前）を止める。表示中の B はゲームの閉じる操作。
        if (!(in.buttons & ButtonB)) cancel_released_ = true;
        else if (cancel_released_ && phase_ != Phase::Live && phase_ != Phase::Returning && phase_ != Phase::ReopeningChat)
            Close();
        StepPhase(status);
        out.error = error_;
        return out;
    }
    // 機能の終わり。持ち主を返し、閉じる要求を出す（画面の仮想表はゲームの側が戻す）。
    void Shutdown() {
        if (Busy()) n_.request_close();
        if (holding_) { n_.release(owner_); n_.returned(owner_); holding_ = false; }
        pending_release_ = false;
        phase_ = Phase::Off;
    }
    // キーボードの待ちを止めるか。チャットが消えるまでは止めない: チャットは貸し出しの手順で閉じ、その手順は
    // キーボードの待ちが動いたままで実機で確かめてある（旧版はキーボードへ取消を直に出して閉じたので、最初から止めていた）。
    bool PausesKeyboard() const { return Busy() && phase_ != Phase::Starting && phase_ != Phase::WaitChat; }
    bool BlocksInput() const {
        return Busy() && (phase_ != Phase::Live || !n_.present() || n_.build_step() < Loaded);
    }

  private:
    static constexpr std::uint32_t Empty = 0x7FFE;
    static constexpr std::size_t MaxItems = 0x7FFE;
    static constexpr unsigned Loaded = 3;
    static constexpr std::uint8_t MenuIdle = 1, MenuRequested = 2;

    void Fail(const char *message) { error_ = message; }
    void ReleaseHold() {
        if (!holding_ && !pending_release_) return;
        holding_ = false;
        pending_release_ = !(n_.release(owner_) && n_.returned(owner_));
    }
    void Finish() {
        n_.disarm();
        n_.clear_items();
        close_ = false;
        phase_ = Phase::Off;
    }
    void BeginReturn() {
        n_.disarm();
        if (!return_chat_) ReleaseHold();
        // 下画面を隠したまま閉じたので、タブが消費しないメニューの旗を下ろす。
        n_.clear_menu_flags();
        n_.clear_items();
        return_keys_ = last_keys_;
        frames_ = 0;
        phase_ = Phase::Returning;
    }
    void StepPhase(const ui::LeaseStatus &status) {
        if (phase_ == Phase::Starting) {
            room_ = n_.room(); frames_ = 0;
            manager_ = n_.manager();
            if (!manager_ || !n_.player_ready()) { Fail("プレイヤーの持ち物を読めない状態です。"); Finish(); return; }
            if (!n_.chat_open() || !n_.only_chat(manager_) || !n_.acquire(owner_, false)) {
                Fail("通常チャットから開いてください。"); Finish(); return;
            }
            holding_ = true;
            phase_ = Phase::WaitChat;
            return;
        }
        if (n_.room() != room_ || n_.manager() != manager_) {
            return_chat_ = false;
            Close();
            if (phase_ != Phase::Returning && !n_.present() && n_.menu_state() != MenuRequested) { BeginReturn(); return; }
        }
        switch (phase_) {
        case Phase::WaitChat:
            if (n_.chat_gone(manager_)) {
                if (close_) BeginReturn();
                else { frames_ = 0; phase_ = Phase::WaitField; }
            } else if (++frames_ > WaitLimit) {
                Fail("チャットの退場を完了できませんでした。");
                ReleaseHold(); Finish();
            }
            return;
        case Phase::WaitField:
            if (close_ || ++frames_ > WaitLimit) {
                if (!close_) Fail("クローゼットを開けませんでした。");
                BeginReturn(); return;
            }
            if (!status.hidden) return;
            n_.arm(room_);
            if (!n_.request_open()) { Fail("クローゼットの開始要求が受理されませんでした。"); BeginReturn(); return; }
            frames_ = 0; phase_ = Phase::Requested;
            return;
        case Phase::Requested:
            if (n_.present()) { frames_ = 0; phase_ = Phase::Live; break; }
            // 受理された要求はメニューの管理の物。出し直さず、生成されずに待機へ戻った時だけ諦める。
            if (n_.menu_state() == MenuIdle) {
                if (!close_) Fail("クローゼットを生成できませんでした。");
                BeginReturn();
            }
            return;
        default: break;
        }
        if (phase_ == Phase::Live) {
            if (n_.take_alloc_failed()) Fail("クローゼットのメモリを確保できません。");
            if (n_.take_gone()) { BeginReturn(); return; }
            if (n_.present() && n_.build_step() < Loaded && ++frames_ > LoadLimit) {
                Fail("クローゼットの読み込みを完了できませんでした。"); Close();
            }
            n_.signal_close();
            n_.shift_pages(before_, after_);
            before_ = after_ = 0;
            return;
        }
        if (phase_ == Phase::Returning) {
            if (!return_chat_) {
                ReleaseHold();
                if (n_.room() != room_ || (status.stage == ui::LeaseStage::Shown && status.restored && !status.requested)) Finish();
            } else if (status.hidden && status.stage == ui::LeaseStage::Hidden && n_.reopen_chat(manager_)) {
                frames_ = 0; phase_ = Phase::ReopeningChat;
            } else if (++frames_ > WaitLimit) {
                Fail("チャットを開き直せませんでした。");
                ReleaseHold(); Finish();
            }
            return;
        }
        if (phase_ == Phase::ReopeningChat) {
            if (n_.chat_open() && n_.chat_waiting(manager_) && n_.hand_over(owner_)) {
                // 隠した下画面を戻さずにチャットへ渡し、タブはチャットの終わり待ちへ。
                holding_ = false;
                n_.wait_chat_end(manager_);
                Finish();
                return;
            }
            if (++frames_ == WaitLimit + 1) Fail("チャットを開き直せませんでした。");
            // 受理した生成中の要求を捨てない。窓が本当に無くなった時だけ下画面を返す。
            if (frames_ > WaitLimit && n_.chat_gone(manager_)) { ReleaseHold(); Finish(); }
        }
    }

    std::uint32_t owner_;
    const ClosetNative &n_;
    Phase phase_ = Phase::Off;
    bool close_ = false, return_chat_ = true, holding_ = false, pending_release_ = false, cancel_released_ = false;
    std::uint32_t room_ = 0;
    void *manager_ = nullptr;
    unsigned frames_ = 0, before_ = 0, after_ = 0;
    std::uint16_t last_keys_ = 0, return_keys_ = 0;
    PageRepeat repeat_;
    const char *error_ = nullptr;
};
} // namespace gohan::features::chat
