#pragma once
#include <cstdint>
namespace gohan::ui {
enum class LeaseStage : std::uint8_t { Shown, Exiting, Hidden, Restoring };
// Resume: 差し込みで止めたフィールドへの切り替えをやり直す。
// SettleParked: 止めた先で入るはずだった状態 7 の後始末をしてタブ選択へ移す（退場は従来の手順が後で出す）。
// CloseKeyboard・CloseScreen・ClearClose: ほかの画面（カタログ・ソパカなど）を閉じる手順。キーボードの閉じる要求、
// 0x20 を立てる、画面が消えたら自分が立てた 0x20 を下ろす。
enum class LeaseCommand : std::uint8_t { None, HideMap, HideOther, HideTab, CloseMenu, CloseChat, Restore, Resume, SettleParked,
                                         CloseKeyboard, CloseScreen, ClearClose };
struct LeaseProbe {
    std::uint32_t room = 0, owners = 0;
    // parked: フィールドへ戻る切り替えを差し込みで止めている。parked_ready: そのうえでメニュー・チャットが消えた。
    bool parked = false, parked_ready = false;
    bool other_close_ready = false, keyboard_open = false, close_requested = false, screen_gone = false;
    bool chat_over = false, tab_settled = false, commands_consumed = false;
    bool tab_command_consumed = false;
    bool map_present = false, other_present = false;
    bool menu_open = false, menu_close_ready = false, chat_close_ready = false, field_ready = false;
    bool hide_done = false, restore_done = false, game_restored = false;
    bool resources_returned = false;
};
class LeaseMachine {
  public:
    static constexpr unsigned MinFrames = 2;
    static constexpr unsigned ParkLimit = 120; // 止めてから片付くまで待つ上限（約 2 秒）
    LeaseCommand Step(const LeaseProbe &p) {
        const bool want = !stopping_ && p.owners && !p.chat_over;
        bool moved = false;
        if (!room_seen_ || p.room != room_) {
            moved = room_seen_;
            room_ = p.room; room_seen_ = true;
            // 部屋が変われば以後の復帰はゲームに任せ、古い閉じる要求も捨てる。
            // 止めている時だけは、ゲームの切り替えを戻さないと地図もタブも出ないままになる（下で扱う）。
            if (moved && !p.parked && (stage_ != LeaseStage::Shown || closing_)) {
                closing_ = false; Enter(LeaseStage::Shown); requested_ = hidden_ = restoring_ = false;
                restored_ = true; holding_ = false; other_phase_ = 0; own_close_ = false; return LeaseCommand::None;
            }
        }
        if (frames_ < MinFrames) ++frames_;
        // 手渡し: 隠したまま、開いたゲームの画面（チャットなど）へ下画面を渡す。戻す命令を出さず、以後はゲームに任せる。
        if (handover_) {
            handover_ = false;
            if (stage_ == LeaseStage::Hidden && !want && !p.parked) {
                hidden_ = requested_ = restoring_ = holding_ = false; restored_ = true;
                Enter(LeaseStage::Shown); return LeaseCommand::None;
            }
        }
        // 差し込みはフィールドへ戻る切り替えを止める。欲しい間だけ立て、戻す命令の前に下ろす。
        holding_ = want && !moved;
        if (!p.parked) parked_frames_ = 0;
        if (p.parked) {
            other_phase_ = 0; own_close_ = false; // 後始末が 0x20 を下ろす
            // 止めた。欲しいままで、メニュー・チャットが消えたら後始末をしてタブ選択へ移し、以後は従来の手順
            // （静止を待って残ったタブ・地図を退場 → Hidden、戻す時はタブ命令 2）。地図の入場は起きない。
            // 要らなければ（部屋の変化・終了を含む）止めた切り替えをやり直す。
            // メニュー・チャットが ParkLimit フレーム消えなければ、やり直して従来の手順（戻してから退場）に任せる。
            const bool stuck = holding_ && ++parked_frames_ > ParkLimit;
            if (holding_ && !stuck) {
                if (!p.parked_ready) return LeaseCommand::None;
                // 後始末でタブ選択へ移った後は、従来の Shown の手順（field_ready を待って退場させる）に戻る。
                closing_ = restoring_ = hidden_ = false; requested_ = false; restored_ = true;
                Enter(LeaseStage::Shown);
                return LeaseCommand::SettleParked;
            }
            if (stage_ == LeaseStage::Hidden && !p.resources_returned && !moved) return LeaseCommand::None;
            closing_ = false; parked_frames_ = 0; hidden_ = requested_ = false; restoring_ = true; restored_ = false;
            Enter(LeaseStage::Restoring); return LeaseCommand::Resume;
        }
        switch (stage_) {
        case LeaseStage::Shown:
            // 二通知・命令3は一度だけ。要求が消えてもゲームの復帰を待つ。
            if (closing_) {
                if (const auto c = StepOtherClose(p); c != LeaseCommand::None || other_phase_) return c;
                if (!p.field_ready) return LeaseCommand::None;
                closing_ = false; requested_ = false; restored_ = true;
            }
            if (!want) return LeaseCommand::None;
            if (p.chat_close_ready || p.menu_close_ready) {
                closing_ = true; requested_ = true; restored_ = false;
                return p.chat_close_ready ? LeaseCommand::CloseChat : LeaseCommand::CloseMenu;
            }
            if (p.other_close_ready) {
                // ほかの画面: キーボードがあれば先に閉じ、無ければ 0x20 で画面を閉じる。
                closing_ = true; requested_ = true; restored_ = false; other_frames_ = 0;
                if (p.keyboard_open) { other_phase_ = 1; return LeaseCommand::CloseKeyboard; }
                other_phase_ = 2; own_close_ = true; return LeaseCommand::CloseScreen;
            }
            if (!p.field_ready) return LeaseCommand::None;
            requested_ = true; restored_ = false;
            Enter(LeaseStage::Exiting);
            return p.map_present ? LeaseCommand::HideMap : p.other_present ? LeaseCommand::HideOther : LeaseCommand::HideTab;
        case LeaseStage::Exiting:
            // 退場中にはまだ地図がある。再出現の判定は Hidden で行う。
            if (frames_ >= MinFrames && p.hide_done) { hidden_ = true; Enter(LeaseStage::Hidden); }
            return LeaseCommand::None;
        case LeaseStage::Hidden:
            if (p.game_restored) {
                hidden_ = requested_ = false; restored_ = true;
                Enter(LeaseStage::Shown); return LeaseCommand::None;
            }
            if (!want && p.resources_returned && p.tab_settled && p.commands_consumed) {
                hidden_ = requested_ = false; restoring_ = true;
                Enter(LeaseStage::Restoring); return LeaseCommand::Restore;
            }
            return LeaseCommand::None;
        case LeaseStage::Restoring:
            if (frames_ >= MinFrames && p.restore_done) {
                restoring_ = false; restored_ = true; Enter(LeaseStage::Shown);
            }
            return LeaseCommand::None;
        }
        return LeaseCommand::None;
    }
    // 排出中も Step を続ける。退場と資源返却が済む前には出し直さない。
    LeaseCommand Shutdown() { stopping_ = true; return LeaseCommand::None; }
    // 次の Step で、持ち主がいなければ Hidden のまま Shown へ移る（Restore を出さない）。一度きり。
    void HandOver() { handover_ = true; }
    bool Drained() const { return !closing_ && stage_ == LeaseStage::Shown; }
    LeaseStage Stage() const { return stage_; }
    bool Requested() const { return requested_; }
    bool Hidden() const { return hidden_; }
    bool Restoring() const { return restoring_; }
    bool Restored() const { return restored_; }
    // フィールドへ戻る切り替えを止めてよいか（毎フレーム、Step の後にゲームへ渡す）。
    bool Holding() const { return holding_; }
  private:
    static constexpr unsigned OtherLimit = 300; // キーボード・画面が消えるのを待つ上限（約 5 秒）
    // ほかの画面を閉じる手順の続き。戻り値が None で other_phase_ が 0 なら、手順は済んで従来の待ち（field_ready）へ。
    LeaseCommand StepOtherClose(const LeaseProbe &p) {
        if (other_phase_ == 1) {
            if (p.keyboard_open) {
                if (++other_frames_ > OtherLimit) other_phase_ = 0; // 閉じない。諦めてゲームに任せる
                return LeaseCommand::None;
            }
            other_phase_ = 2; other_frames_ = 0;
            // キーボードを閉じると画面ごと終わる物もある。残っていれば 0x20 で閉じる。
            if (!p.screen_gone && !p.close_requested) { own_close_ = true; return LeaseCommand::CloseScreen; }
        }
        if (other_phase_ == 2) {
            const bool timeout = !p.screen_gone && ++other_frames_ > OtherLimit;
            if (!p.screen_gone && !timeout) return LeaseCommand::None;
            other_phase_ = 0;
            // 画面が消えても 0x20 が残る物（カタログ）がある。残すと次に開いた画面がすぐ閉じる。
            if (own_close_ && p.close_requested) { own_close_ = false; return LeaseCommand::ClearClose; }
            own_close_ = false;
        }
        return LeaseCommand::None;
    }
    void Enter(LeaseStage s) { stage_ = s; frames_ = 0; }
    LeaseStage stage_ = LeaseStage::Shown;
    unsigned frames_ = 0, parked_frames_ = 0, other_frames_ = 0, other_phase_ = 0;
    bool own_close_ = false;
    std::uint32_t room_ = 0;
    bool room_seen_ = false, closing_ = false, requested_ = false, hidden_ = false;
    bool restoring_ = false, restored_ = true, stopping_ = false, holding_ = false, handover_ = false;
};
} // namespace gohan::ui
