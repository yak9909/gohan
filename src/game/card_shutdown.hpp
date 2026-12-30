#pragma once
namespace gohan::game::card {
// 画面の同期停止を待つのではなくゲームスレッドを停止する。PCでは停止操作を代役で試験する。
struct StopBackend {
    bool (*alreadyStopped)();
    void (*lock)();
    void (*unlock)();
    unsigned (*active)();
    void (*wait)();
};
inline constexpr unsigned StopAttempts = 32;
// 最終処理は必ず一度、停止中に呼ぶ。戻り値は活動中のコールバックが観測されなかったか。
bool FinishStoppedWith(const StopBackend &, void (*finish)());
bool FinishStopped(void (*finish)());
} // namespace gohan::game::card
