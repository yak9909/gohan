#pragma once
#include "game/choice_list.hpp"
#include "ui/window_keys.hpp"
#include "ui/owned_panel.hpp"

// 下画面に、会話の選択肢と同じ一覧を出す。
namespace gohan::ui {
class ChoicePanel : public OwnedPanel<game::ChoiceList, 1u << 10> {
  public:
    // 6 行まで。前の一覧が片付いていなければ false。
    bool Show(std::vector<std::u16string> rows, int cancel_row) {
        if (InUse()) return false;
        Content().Prepare(std::move(rows), cancel_row);
        Open();
        return true;
    }
    void Step(const LeaseStatus &status, const input::Snapshot &pad) {
        Content().SetInput(WindowKeys(pad), pad.touching, pad.x, pad.y);
        OwnedPanel::Step(status);
    }
};
} // namespace gohan::ui
