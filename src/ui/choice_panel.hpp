#pragma once
#include "game/choice_list.hpp"
#include "ui/window_keys.hpp"
#include "ui/owned_panel.hpp"
#include "core/signal.hpp"

// 下画面に、会話の選択肢と同じ一覧を出す。
namespace gohan::ui {
class ChoicePanel : public OwnedPanel<game::ChoiceList, 1u << 10> {
  public:
    // 6 行まで。前の一覧が片付いていなければ false。
    bool Show(std::vector<std::u16string> rows, int cancel_row) {
        if (InUse()) return false;
        Content().Prepare(std::move(rows), cancel_row);
        const auto next = generation_.Get() + 1; generation_.Set(next ? next : 1);
        Open();
        return true;
    }
    // 前の一覧の退場後に、ほかの機能が出した一覧を識別する。
    std::uint32_t Generation() const { return generation_.Get(); }
    void Step(const LeaseStatus &status, const input::Snapshot &pad) {
        Content().SetInput(WindowKeys(pad), pad.touching, pad.x, pad.y);
        OwnedPanel::Step(status);
    }
  private:
    core::AtomicValue<std::uint32_t> generation_;
};
} // namespace gohan::ui
