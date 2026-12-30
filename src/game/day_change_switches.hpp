#pragma once
#include "game/code_ownership.hpp"
#include "game/day_change_table.hpp"
#include "game/patch_set.hpp"
#include <algorithm>
#include <iterator>

// 日替わりの処理を、呼び出しの命令の書き換えで 1 つずつ止める。元の命令が 1 か所でも違えば何も書かない。PC で試験する。
namespace gohan::game::day_change {
class Switches {
  public:
    explicit Switches(const PatchMemory &memory) : memory_(memory) {}
    Switches(const Switches &) = delete;
    Switches &operator=(const Switches &) = delete;
    Result Wire() {
        if (count_) return Result::Ok;
        unsigned count = 0;
        const auto add = [&](std::uint32_t address) { // 隣り合う呼び出しは、同じ語に入ることがある
            for (unsigned i = 0; i < count; ++i) if (words_[i].address == address) return true;
            if (!memory_.read(address, words_[count].original)) return false;
            words_[count].address = address;
            words_[count].now = words_[count].original;
            ++count;
            return true;
        };
        for (const auto &site : Sites) {
            const auto bytes = Bytes(site.how);
            for (std::uint32_t at = site.address; at < site.address + bytes; at += 2) if (!add(at & ~3u)) return Result::Unsupported;
            std::uint32_t code = 0;
            for (std::uint32_t k = 0; k < bytes; k += 2) code |= std::uint32_t(Half(words_, count, site.address + k)) << (8 * k);
            if (WordCrc32(code) != site.crc) return Result::Unsupported;
        }
        for (unsigned i = 0; i < count; ++i) {
            if (!code_ownership::Take(this, words_[i].address)) { code_ownership::Release(this); return Result::Unsupported; }
            code_ownership::Remember(this, words_[i].address, words_[i].original);
        }
        count_ = count;
        return Result::Ok;
    }
    // keep: 行う処理の印（表の並びの順）。
    Result Set(unsigned group, std::uint32_t keep) {
        if (!count_ || group >= GroupCount) return Result::Unsupported;
        const auto g = Groups[group];
        for (unsigned i = 0; i < g.count; ++i) stopped_[g.first + i] = !(keep >> i & 1);
        return Apply();
    }
    void Shutdown() {
        if (!count_) return;
        std::fill(std::begin(stopped_), std::end(stopped_), false);
        if (Apply() != Result::Ok) return; // 戻せなかった語は、持ち主のまま残す
        code_ownership::Release(this);
        count_ = 0;
    }

  private:
    struct Word { std::uint32_t address = 0, original = 0, now = 0; };
    static constexpr std::uint32_t Bytes(How how) { return (how == How::SkipRegister || how == How::KeepItems) ? 2 : 4; }
    static std::uint16_t Half(const Word *words, unsigned count, std::uint32_t at) {
        for (unsigned i = 0; i < count; ++i) if (words[i].address == (at & ~3u)) return std::uint16_t(words[i].original >> (at & 2) * 8);
        return 0;
    }
    static constexpr std::uint32_t Replacement(How how) {
        constexpr std::uint32_t Nothing = 0x46C0, Zero = 0x2000; // MOV R8, R8 / MOVS R0, #0
        switch (how) {
        case How::KeepItems: return Zero;
        case How::Zero: return Nothing << 16 | Zero;
        case How::SkipArm: return 0xE320F000;   // NOP
        case How::ZeroArm: return 0xE3A00000;   // MOV R0, #0
        case How::ReturnArm: return 0xE12FFF1E; // BX LR
        default: return Nothing << 16 | Nothing;
        }
    }
    Result Apply() {
        bool ok = true;
        for (unsigned i = 0; i < count_; ++i) {
            auto &word = words_[i];
            auto next = word.original;
            for (unsigned o = 0; o < std::size(Options); ++o) {
                if (!stopped_[o]) continue;
                for (unsigned s = 0; s < Options[o].count; ++s) {
                    const auto &site = Sites[Options[o].first + s];
                    for (std::uint32_t k = 0; k < Bytes(site.how); k += 2) {
                        const auto at = site.address + k;
                        if ((at & ~3u) != word.address) continue;
                        const auto shift = (at & 2) * 8;
                        next = (next & ~(0xFFFFu << shift)) | (Replacement(site.how) >> (8 * k) & 0xFFFF) << shift;
                    }
                }
            }
            if (next == word.now) continue;
            if (!memory_.write(word.address, next)) { ok = false; continue; }
            memory_.sync(word.address, 4);
            word.now = next;
        }
        return ok ? Result::Ok : Result::Failed;
    }
    const PatchMemory &memory_;
    Word words_[2 * std::size(Sites)]{};
    unsigned count_ = 0;
    bool stopped_[std::size(Options)]{};
};
} // namespace gohan::game::day_change
