#pragma once
#include "game/panel_content.hpp"
#include "game/lyt/arc_layout.hpp"
#include "game/native_input.hpp"
#include "game/vtable_override.hpp"
#include <string>
#include <vector>
namespace gohan::game {
struct CatalogRow {
    std::string text, prefix, extra;
    unsigned message = 0; // メッセージ番号 + 1（0 は無し）
};
class CatalogContent final : public PanelContent {
  public:
    bool Set(std::vector<CatalogRow>, std::string label, bool extras);
    void SetExtra(int row, const std::string &); // 出したまま、行の追加テキストだけを替える
    PanelBuild Build() override;
    void Show(bool) override;
    void Update() override;
    bool Finished() const override;
    void Draw() override;
    void Detach() override;
    void Reset() override;
    void Input(const NativeTouch &t) { touch_ = t; }
    // 普通のチャットの上に重ねる（描く時に一番前の優先度で登録する）。組み立てる前に決める。
    void SetFront(bool front) { front_ = front; }
    // A で今の行を決める（行の決定のアニメを通す）。決めた行の番号、決められなければ -1。
    int Confirm();
    // 枠か一覧のアニメの途中と、隠している間は、行の操作（触れる・十字・A）を受けない。
    bool InputLocked() const;
    void Select(int); // 十字の移動。動いたら音を鳴らし、見えていなければ端に入るだけ送る
    void Place(int);  // 外から合わせる。音は鳴らさず、見えていなければ先頭に置く
    int Selected() const;
    int VisibleRows() const;
    int TakeDecision();
    bool Empty() const { return !list_ && !frame_.Ready(); }
    // ゲームの一覧部品は同時に一組だけ。カード専用の同期資源読み込みを選べる。
    static bool Available();
    void SetSynchronousArc(bool sync) { synchronous_ = sync; }
    // 強制終了専用。描画・仮想表を外し、GPUを参照し得る残りの資源を返さない。
    void AbandonStopped();
    static bool Wire();
    static void Shutdown();
  private:
    static int BuildItems(generated::InstSelect8 *);
    static void *WordAt(generated::InstSelect8 *, int);
    static void SetSelect(generated::InstSelect8 *, int, int);
    static void WaitCalc(generated::InstSelect8 *);
    static void Drag(void *);
    void ExtraRows();
    lyt::Arc arc_;
    lyt::ArcLayout frame_;
    lyt::InOut motion_;
    alignas(8) generated::UiAnim kind_{};
    generated::InstSelect8 *list_ = nullptr;
    VtableOverride<26, 4> table_;
    struct Word {
        alignas(8) generated::ScriptWordFix38 fixed{};
        std::u16string text, extra;
        bool use_fixed = false;
    };
    std::vector<CatalogRow> rows_;
    std::vector<Word> words_;
    std::vector<std::uint8_t> layout_data_;
    std::string label_;
    NativeTouch touch_;
    struct Extra {
        generated::NwLytTextBox *name = nullptr, *box = nullptr;
        float x = 0, y = 0, name_x = 0, name_y = 0;
    } extra_[8];
    bool synchronous_ = false, extras_ = false, setup_ = false, kind_made_ = false, shown_ = false, started_ = false, front_ = false;
    int decision_ = -1;
    void *confirmed_node_ = nullptr; // A で決めた行の部品。決定のアニメの完了で二重に取らない
    void *selected_node_ = nullptr;  // 見た目を付けている選択中の行の部品
};
}
