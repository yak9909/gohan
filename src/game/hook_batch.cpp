#include "game/hook_batch.hpp"
#include "game/code_ownership.hpp"

namespace gohan::game {
namespace {
class Pause {
  public:
    explicit Pause(const HookBackend &backend) : backend_(backend), resume_(backend.pause()) {}
    ~Pause() { backend_.resume(resume_); }
  private:
    const HookBackend &backend_;
    bool resume_;
};
// 自分のフックやパッチが先に書き換えた語は、控えてある元の語を読む。
bool ReadOriginal(const HookBackend &backend, std::uintptr_t address, std::uint8_t &byte) {
    std::uint32_t word;
    if (!code_ownership::Original(address & ~std::uintptr_t(3), word)) return backend.read(address, byte);
    byte = std::uint8_t(word >> (8 * (address & 3)));
    return true;
}
bool ReadWord(const HookBackend &backend, std::uintptr_t address, std::uint32_t &word) {
    word = 0;
    for (unsigned i = 0; i < 4; ++i) {
        std::uint8_t byte;
        if (!backend.read(address + i, byte)) return false;
        word |= std::uint32_t(byte) << (8 * i);
    }
    return true;
}
}
bool VerifyCode(const HookBackend &backend, std::span<const CodeCheck> checks) {
    for (const auto &check : checks) {
        if (!check.length || check.address + check.length < check.address) return false;
        std::uint32_t crc = 0xFFFFFFFFu;
        for (std::uint32_t i = 0; i < check.length; ++i) {
            std::uint8_t byte;
            if (!ReadOriginal(backend, check.address + i, byte)) return false;
            crc ^= byte;
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xEDB88320u);
        }
        if ((crc ^ 0xFFFFFFFFu) != check.crc) return false;
    }
    return true;
}
bool PcRelativeInstruction(std::uint32_t w) {
    // 分岐、PC を基準/値に使う load/store・算術、PC を含む複数転送を拒否する。
    // 未対応の命令群も許可せず、入口の PUSH 等だけを安全に移す。
    if (w == 0xE320F000u) return false; // 何もしない命令。決まりで 1 になっている欄が、書き込み先 PC と同じ形に見える
    const unsigned group = (w >> 25) & 7;
    const unsigned rn = (w >> 16) & 15, rd = (w >> 12) & 15;
    if (group == 5 || group == 7) return true;
    if (group == 4) return rn == 15 || (w & (1u << 15));
    if (group == 6) return rn == 15;
    if (group == 2 || group == 3) return rn == 15 || rd == 15 || (group == 3 && (w & 15) == 15);
    return rn == 15 || rd == 15 || (!(w & (1u << 25)) && ((w & 15) == 15 || ((w & 16) && ((w >> 8) & 15) == 15)));
}
Result HookBatch::Wire() {
    if (installed_) return Result::Ok;
    if (!backend_.supported() || specs_.empty()) return Result::Unsupported;
    Pause pause(backend_);
    for (const auto &spec : specs_) {
        if (!spec.callback || spec.check.length < 4 || spec.check.length > 64 ||
            (spec.check.address & 3) || !VerifyCode(backend_, {&spec.check, 1})) return Result::Unsupported;
        std::uint32_t first;
        if (!ReadWord(backend_, spec.check.address, first)) return Result::Unsupported;
        if (spec.kind != HookKind::Redirect && PcRelativeInstruction(first)) return Result::Unsupported;
    }
    for (const auto &spec : specs_) {
        std::uint32_t original;
        if (!ReadWord(backend_, spec.check.address, original) || !code_ownership::Take(this, spec.check.address)) {
            code_ownership::Release(this);
            return Result::Unsupported;
        }
        code_ownership::Remember(this, spec.check.address, original);
    }
    for (unsigned i = 0; i < specs_.size(); ++i) {
        if (!backend_.install(this, i, specs_[i])) {
            while (installed_) backend_.remove(this, --installed_);
            code_ownership::Release(this);
            return Result::Failed;
        }
        ++installed_;
    }
    return Result::Ok;
}
void HookBatch::Shutdown() {
    if (!installed_) return;
    Pause pause(backend_);
    ShutdownStopped();
}
void HookBatch::ShutdownStopped() {
    if (!installed_) return;
    while (installed_) backend_.remove(this, --installed_);
    code_ownership::Release(this);
}
} // namespace gohan::game
