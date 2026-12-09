#pragma once
#include <cstdint>
namespace gohan::ui {
enum class LeaseStage : std::uint8_t { Shown, Exiting, Hidden, Restoring };
// Resume: 差し込みで止めたフィールドへの切り替えをやり直す。
// SettleParked: 止めた先で入るはずだった状態 7 の後始末をしてタブ選択へ移し、残ったタブ・地図を従来の退場で引っ込める。
enum class LeaseCommand : std::uint8_t { None, HideMap, HideOther, HideTab, CloseMenu, CloseChat, Restore, Resume, SettleParked };
struct LeaseProbe {
    std::uint32_t room = 0, owners = 0;
    // parked: フィールドへ戻る切り替えを差し込みで止めている。parked_ready: そのうえでメニュー・チャットが消えた。
    bool parked = false, parked_ready = false;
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
                restored_ = true; holding_ = false; return LeaseCommand::None;
            }
        }
        if (frames_ < MinFrames) ++frames_;
        // 差し込みはフィールドへ戻る切り替えを止める。欲しい間だけ立て、戻す命令の前に下ろす。
        holding_ = want && !moved;
        if (!p.parked) parked_frames_ = 0;
        if (p.parked) {
            // 止めた。欲しいままで、メニュー・チャットが消えたら後始末をしてタブ選択へ移し、残ったタブ・地図は
            // 従来の退場で引っ込める（以後は従来の Exiting → Hidden、戻す時はタブ命令 2）。地図の入場は起きない。
            // 要らなければ（部屋の変化・終了を含む）止めた切り替えをやり直す。
            // メニュー・チャットが ParkLimit フレーム消えなければ、やり直して従来の手順（戻してから退場）に任せる。
            const bool stuck = holding_ && ++parked_frames_ > ParkLimit;
            if (holding_ && !stuck) {
                if (!p.parked_ready) return LeaseCommand::None;
                if (stage_ != LeaseStage::Hidden) {
                    closing_ = restoring_ = hidden_ = false; requested_ = true; restored_ = false;
                    Enter(LeaseStage::Exiting);
                }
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
                if (!p.field_ready) return LeaseCommand::None;
                closing_ = false; requested_ = false; restored_ = true;
            }
            if (!want) return LeaseCommand::None;
            if (p.chat_close_ready || p.menu_close_ready) {
                closing_ = true; requested_ = true; restored_ = false;
                return p.chat_close_ready ? LeaseCommand::CloseChat : LeaseCommand::CloseMenu;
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
    bool Drained() const { return !closing_ && stage_ == LeaseStage::Shown; }
    LeaseStage Stage() const { return stage_; }
    bool Requested() const { return requested_; }
    bool Hidden() const { return hidden_; }
    bool Restoring() const { return restoring_; }
    bool Restored() const { return restored_; }
    // フィールドへ戻る切り替えを止めてよいか（毎フレーム、Step の後にゲームへ渡す）。
    bool Holding() const { return holding_; }
  private:
    void Enter(LeaseStage s) { stage_ = s; frames_ = 0; }
    LeaseStage stage_ = LeaseStage::Shown;
    unsigned frames_ = 0, parked_frames_ = 0;
    std::uint32_t room_ = 0;
    bool room_seen_ = false, closing_ = false, requested_ = false, hidden_ = false;
    bool restoring_ = false, restored_ = true, stopping_ = false, holding_ = false;
};
} // namespace gohan::ui
