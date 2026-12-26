#pragma once
#include "game/generated/api.hpp"
#include "game/native_input.hpp"
#include <cstdint>
#include <span>

namespace gohan::game {
// 窓へ渡すボタン（押している物）。
struct MenuKeys { bool a = false, b = false, up = false, down = false, left = false, right = false; };
// 押しているボタンから、ゲームのメニューが読む「押した瞬間」と「リピート」を作る。間隔はゲームと同じ。
class MenuPad {
  public:
    struct Out { std::uint32_t trigger = 0, repeat = 0; };
    void Begin(const MenuKeys &held); // 今押している物は、離すまで新しい押下にしない
    Out Step(const MenuKeys &keys);
  private:
    std::uint32_t previous_ = 0, hold_[32]{};
};
// ゲームの窓の処理を、こちらの入力で動かす。
class WindowInput {
  public:
    void Set(const MenuKeys &keys, bool touching, int x, int y) { keys_ = keys; touching_ = touching; x_ = x; y_ = y; }
    void Begin(); // 開いた時。今押している物と触れている指は、離すまで使わない
    template <class Update> void Run(Update update) {
        if (!touching_) blocked_ = false;
        touch_.Step(x_, y_, touching_ && !blocked_);
        const auto keys = pad_.Step(keys_);
        NativeInputInjection inject;
        inject.Begin(touch_, keys.trigger, keys.repeat);
        update();
    }
  private:
    MenuPad pad_;
    NativeTouch touch_;
    MenuKeys keys_;
    bool touching_ = false, blocked_ = true;
    int x_ = 0, y_ = 0;
};
// ゲームの持ち物の選択窓（最大 6 行）をそのまま使う。行の選択・音・アニメは窓が持つ。
// 組み立ては 1 フレームに 1 段。全部ゲームのスレッドで触る。
class ChoiceWindow {
  public:
    static constexpr unsigned RowSlots = 6, RowChars = 10;
    struct Row { const char16_t *text; std::uint32_t sound; };
    using Keys = MenuKeys;

    ChoiceWindow() = default;
    ChoiceWindow(const ChoiceWindow &) = delete;
    ChoiceWindow &operator=(const ChoiceWindow &) = delete;
    // itm_slct_win.arc を読む（窓が自分の保持体に読む）。読み終えたら true。読み終えるまで Reset しない。
    bool LoadStep();
    bool Loading() const { return made_ && !loaded_; }
    // 組む。行の文字箱が無ければ false。
    bool Build();
    bool Built() const { return built_; }
    // 開く。(x, y) は基準の中心（下画面の中心が原点、y は上が正）、size は基準の一辺。出ていれば開かない。
    // held = 開いた時に押しているボタン（離すまで新しい押下として扱わない）。
    bool Open(std::span<const Row> rows, int cancel_row, float x, float y, float size, const Keys &held);
    bool Busy() const;
    // 閉じ始める（出ていなければ何もしない）。
    void Close();
    // 毎フレーム: 窓の更新。その間だけボタンを窓が読む欄へ入れて戻す。touch があればゲームのタッチも差し替える。
    void Step(const Keys &keys, const NativeTouch *touch = nullptr);
    // 決まった行（取消・窓の外のタッチは −1 のまま）。受け取ったら消える。
    int TakeDecision() { const int d = decided_; decided_ = -1; return d; }
    generated::SsysMaLayoutNode *Layout() {
        return made_ ? reinterpret_cast<generated::SsysMaLayoutNode *>(Window()->layout) : nullptr;
    }
    void Reset(); // 描画の登録を外してから呼ぶ。

  private:
    generated::ItemSelectWindow *Window() { return reinterpret_cast<generated::ItemSelectWindow *>(window_); }
    const generated::ItemSelectWindow *Window() const {
        return reinterpret_cast<const generated::ItemSelectWindow *>(window_);
    }
    // 窓の実体（2,832 B 以上）と、基準のペインの代わり（+72/+76 = 大きさだけ読まれる）。
    alignas(8) std::uint8_t window_[2880]{};
    alignas(8) std::uint8_t anchor_[80]{};
    bool made_ = false, loaded_ = false, built_ = false;
    MenuPad pad_;
    int decided_ = -1;
    unsigned row_count_ = 0;
};
// ゲームの物が持つ Layout を下画面の描画リストへ載せる（載っていれば重ねない）・外す。
void LinkLowerLayout(generated::SsysMaLayoutNode *);
void UnlinkLayout(generated::SsysMaLayoutNode *);

// 「〈動作〉／やめる」の二択と、3 行までの選択。出す時だけ窓を作り、閉じ終わったら返す。
class ConfirmChoice {
  public:
    enum class Result { None, Yes, No };
    static constexpr unsigned MaxRows = 3;
    // action は 10 字まで。前の物が片付いていなければ false。
    bool Open(float x, float y, const char16_t *action, std::uint32_t sound);
    // cancel: B・窓の外を触れた時に選んだ事にする行。文字は、窓が閉じるまで生きている物を渡す。
    bool Open(float x, float y, std::span<const ChoiceWindow::Row> rows, unsigned cancel);
    bool Busy() const { return wanted_ || window_.Loading() || window_.Built() || retiring_; }
    // 窓が出る前に取消になり、読み込みの終わりだけを待っている。
    bool Discarding() const { return !wanted_ && window_.Loading(); }
    // 毎フレーム。valid が偽になったら取消にして閉じる。touching・tx・ty は下画面の画素。
    void Step(bool valid, const ChoiceWindow::Keys &keys, bool touching, int tx, int ty);
    Result TakeResult() { const auto r = result_; result_ = Result::None; return r; } // Yes は 1 行目
    unsigned Row() const { return row_; } // 決まった行。取消なら cancel の行
    // 読み込みの途中なら窓の器を残す（読み込み係が書く先をなくさない）。
    void Shutdown();

  private:
    ChoiceWindow window_;
    NativeTouch touch_;
    ChoiceWindow::Row rows_[MaxRows]{};
    unsigned count_ = 0, cancel_ = 0, row_ = 0;
    float x_ = 0, y_ = 0;
    unsigned wait_ = 0;
    bool wanted_ = false, opened_ = false, shown_ = false, retiring_ = false, touch_blocked_ = false;
    Result result_ = Result::None;
};
} // namespace gohan::game
