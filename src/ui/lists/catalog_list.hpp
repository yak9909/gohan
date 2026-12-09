#pragma once
#include "core/sync.hpp"
#include "game/catalog_content.hpp"
#include "ui/bottom_screen_panel.hpp"
#include "ui/lists/list_model.hpp"
namespace gohan::ui::lists {
class CatalogList {
  public:
    CatalogList() : panel_(content_, 1) {}
    // confirm_with_a が false なら A で決めない（A を別の操作に使う画面。十字とタッチで選ぶだけ）。
    bool Show(std::vector<Row>, std::string message_label = {}, bool extra_text = true, bool confirm_with_a = true);
    int Selected();       // 今の選択（表示していなければ -1）
    void Select(int row); // 選択を外から合わせる（表示中なら次のフレームで反映）
    void Close();
    void Stop();
    bool Drained();
    bool Cleanup();
    int TakeDecision();
    void Step(const LeaseStatus &, unsigned directions, unsigned now, bool touching, int x, int y, bool confirm, bool input_enabled = true);
  private:
    core::SpinMutex mutex_;
    ListModel model_;
    game::CatalogContent content_;
    BottomScreenPanel panel_;
    DpadRepeat repeat_;
    game::NativeTouch touch_;
    std::string label_;
    unsigned generation_ = 0;
    bool wanted_ = false, extras_ = true, stopping_ = false, confirm_ = false, confirm_with_a_ = true;
    int decision_ = -1, selected_ = -1, select_ = -1;
};
}
