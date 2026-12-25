#pragma once
#include <cstdint>

// メニューの画面の読み込みを、そのフレームのうちに待ってよい時間の決まり。ゲームに触らず、PC で試験する。
namespace gohan::game::menu_load {
// 画面の作成が返す値: 1 失敗、2 できた。ほかは「まだ」。
constexpr bool Finished(int result) { return result == 1 || result == 2; }
// 続く 2 秒の間に、合わせて 250 ミリ秒まで待つ。終わらない読み込みがあっても、その後はゲームの元の進め方に戻る。
class WaitBudget {
  public:
    static constexpr std::uint32_t Most = 250, Window = 2000; // ミリ秒
    bool Allow(std::uint32_t now) {
        if (!used_ || now - start_ >= Window) {
            start_ = now;
            spent_ = 0;
            used_ = true;
        }
        return spent_ < Most;
    }
    void Spend(std::uint32_t ms) { spent_ = ms < Most - spent_ ? spent_ + ms : Most; }

  private:
    std::uint32_t start_ = 0, spent_ = 0;
    bool used_ = false;
};
// create を、できるまで繰り返す。clock はミリ秒の時計、nap は 1 ミリ秒休む（その間に別のスレッドがファイルを読む）。
template <class Create, class Clock, class Nap>
int Hurry(WaitBudget &budget, Create create, Clock clock, Nap nap) {
    int result = create();
    std::uint32_t before = clock();
    while (!Finished(result) && budget.Allow(before)) {
        nap();
        result = create();
        const std::uint32_t now = clock();
        budget.Spend(now - before > 1 ? now - before : 1); // 時計が進まなくても、必ず終わる
        before = now;
    }
    return result;
}
} // namespace gohan::game::menu_load
