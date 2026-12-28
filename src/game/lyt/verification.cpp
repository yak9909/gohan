#include "game/lyt/verification.hpp"
#include "game/code_ownership.hpp"
#include <CTRPluginFramework.hpp>

namespace gohan::game::lyt::detail {
InstallResult VerifyRenderer() {
    if (CTRPluginFramework::Process::GetTitleID() != 0x0004000000086200ULL)
        return InstallResult::WrongTitle;
    for (const auto &check : RendererChecks) {
        // 地図の再生フックは描画の初期化より先に入る。所有中の入口だけ元の命令で照合する。
        std::uint32_t original = 0;
        const bool replayHook = check.address == generated::ssys_ma_lyt_Layout_ReplayRecordedList_addr &&
                                code_ownership::Original(check.address, original);
        std::uint32_t crc = 0xFFFFFFFFu;
        for (std::uint32_t i = 0; i < check.bytes; ++i) {
            std::uint8_t byte;
            if (!CTRPluginFramework::Process::Read8(check.address + i, byte))
                return InstallResult::Unreadable;
            if (replayHook && i < sizeof(original))
                byte = static_cast<std::uint8_t>(original >> (8 * i));
            crc ^= byte;
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xEDB88320u);
        }
        if ((crc ^ 0xFFFFFFFFu) != check.crc32)
            return InstallResult::Mismatch;
    }
    return InstallResult::Ready;
}
} // namespace gohan::game::lyt::detail
