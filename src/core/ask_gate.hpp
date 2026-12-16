#pragma once

namespace gohan::core {
// 固定・保存の戻しは、断られた ON を毎フレーム頼み直す。間が空いた頼みだけを新しい操作とみなす（読み直しと通知を 1 回にする）。
class AskGate {
  public:
    static constexpr unsigned Gap = 30;
    // 毎フレーム、そのフレームに頼まれたかを渡す。新しい操作なら true。
    bool Step(bool asked) {
        if (!asked) {
            if (quiet_ < Gap) ++quiet_;
            return false;
        }
        const bool fresh = quiet_ >= Gap;
        quiet_ = 0;
        return fresh;
    }
  private:
    unsigned quiet_ = Gap;
};
} // namespace gohan::core
