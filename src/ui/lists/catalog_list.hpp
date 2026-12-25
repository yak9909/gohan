#pragma once
#include "core/sync.hpp"
#include "game/catalog_content.hpp"
#include "ui/bottom_screen_panel.hpp"
#include "ui/lists/list_model.hpp"
namespace gohan::ui::lists {
class CatalogList {
  public:
    CatalogList() : panel_(content_, 1) {}
    // 触れた行は、1 回目は選ぶだけで、選んである行にもう一度触れると決まる。
    // confirm_with_a が false なら A で決めず、十字で動いた行をそのまま決めた行として返す（A を別の操作に使う画面）。
    // 先頭の行を選んで出す。ほかの行から始める時は、続けて Select を呼ぶ。
    // over_chat が真なら下画面を隠さず、普通のチャットの上に重ねる。今の重ね方と違う一覧が残っていれば false。
    bool Show(std::vector<Row>, std::string message_label = {}, bool extra_text = true, bool confirm_with_a = true,
              bool over_chat = false);
    // 誰かが出している（出す途中・片付け途中を含む）。
    bool InUse();
    void Select(int row); // 選択を外から合わせる（表示中なら次のフレームで反映）。音は鳴らさず、決めた行にもしない
    void SetExtra(int row, const std::string &); // 出したまま、行の追加テキストだけを替える。選択と送りの位置はそのまま
    std::uint32_t Generation(); // 今の一覧の番号。差し替えると変わる。出した側が覚えておけば、ほかの機能に替えられた事が分かる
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
    bool wanted_ = false, extras_ = true, stopping_ = false, confirm_ = false, confirm_with_a_ = true, over_chat_ = false;
    int decision_ = -1, selected_ = 0, select_ = -1; // selected_: 組み直した時に戻す行
};
}
