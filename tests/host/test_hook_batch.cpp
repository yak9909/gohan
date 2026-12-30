#include "game/hook_batch.hpp"
#include <cassert>
#include <map>
#include <vector>

using namespace gohan::game;
namespace {
std::map<std::uintptr_t, std::uint32_t> words;
std::vector<unsigned> installed, removed;
bool paused = false, supported = true;
unsigned fail = 99, pauses = 0, resumes = 0, pauseCalls = 0, resumeCalls = 0;
bool Supported() { return supported; }
bool Pause() { ++pauseCalls; const bool own = !paused; paused = true; if (own) ++pauses; return own; }
void Resume(bool own) { ++resumeCalls; if (own) { paused = false; ++resumes; } }
bool Read(std::uintptr_t address, std::uint8_t &byte) {
    assert(paused);
    auto it = words.find(address & ~std::uintptr_t(3));
    if (it == words.end()) return false;
    byte = (it->second >> (8 * (address & 3))) & 255; return true;
}
bool Install(void *, unsigned i, const HookSpec &) { assert(paused); if (i == fail) return false; installed.push_back(i); return true; }
void Remove(void *, unsigned i) { assert(paused); removed.push_back(i); }
const HookBackend backend{Supported, Pause, Resume, Read, Install, Remove};
bool Word(std::uintptr_t address, std::uint32_t &word) { if (!words.contains(address)) return false; word = words[address]; return true; }
bool Write(std::uintptr_t a, std::uint32_t w) { words[a] = w; return true; }
void Sync(std::uintptr_t, std::size_t) {}
}
int main() {
    const HookSpec specs[] = {{{4, 4, WordCrc32(0xE92D4010u)}, 128}, {{8, 4, WordCrc32(0xE1A00000u)}, 132, HookKind::Mitm}, {{12, 4, WordCrc32(0xE92D4070u)}, 136}};
    words = {{4, 0xE92D4010u}, {8, 0xE1A00000u}, {12, 0xE92D4070u}};
    for (unsigned failure = 0; failure < 3; ++failure) {
        fail = failure; installed.clear(); removed.clear();
        HookBatch batch(backend, specs);
        assert(batch.Wire() == Result::Failed);
        assert(installed.size() == failure && removed.size() == failure);
        for (unsigned i = 0; i < failure; ++i) assert(removed[i] == failure - 1 - i);
        batch.Shutdown(); assert(removed.size() == failure && !paused);
    }
    fail = 99; installed.clear(); removed.clear();
    {
        const HookSpec repeated[] = {specs[0], specs[0]};
        HookBatch batch(backend, repeated);
        assert(batch.Wire() == Result::Unsupported && installed.empty());
    }
    {
        HookBatch batch(backend, specs), duplicate(backend, specs);
        assert(batch.Wire() == Result::Ok && batch.Wire() == Result::Ok);
        assert(installed.size() == 3 && duplicate.Wire() == Result::Unsupported);
        const PatchWord patch_words[] = {{8, 0, WordCrc32(words[8])}};
        const PatchMemory memory{Word, Write, Sync};
        PatchSet patch(memory, patch_words);
        assert(patch.Wire() == Result::Unsupported);
        batch.Shutdown(); assert((removed == std::vector<unsigned>{2, 1, 0}));
        assert(patch.Wire() == Result::Ok && duplicate.Wire() == Result::Unsupported);
        patch.Shutdown(); assert(duplicate.Wire() == Result::Ok);
    }
    // 停止済みの終了は、フレーム同期のPauseもResumeも呼ばず所有をすべて解く。
    {
        HookBatch batch(backend, specs), next(backend, specs);
        removed.clear();
        assert(batch.Wire() == Result::Ok);
        paused = true; // 呼出元が停止済み。
        const auto p = pauseCalls, r = resumeCalls;
        batch.ShutdownStopped(); batch.ShutdownStopped(); batch.Shutdown();
        assert((removed == std::vector<unsigned>{2, 1, 0}));
        assert(paused && pauseCalls == p && resumeCalls == r);
        paused = false;
        assert(next.Wire() == Result::Ok);
        next.Shutdown();
    }
    supported = false;
    HookBatch wrong(backend, specs);
    const auto before = pauses;
    assert(wrong.Wire() == Result::Unsupported && pauses == before);
    supported = true;
    for (unsigned bad = 0; bad < 2; ++bad) {
        const auto original = words[8];
        if (!bad) words.erase(8); else words[8] ^= 1;
        HookBatch batch(backend, specs); installed.clear();
        assert(batch.Wire() == Result::Unsupported && installed.empty());
        words[8] = original;
    }
    const std::uint32_t pc_words[] = {0xE59F0004u, 0x159F0004u, 0xE24F0008u, 0xEA000000u, 0xE1A0000Fu, 0xED9F0A00u};
    for (auto pc : pc_words) for (auto kind : {HookKind::Hook, HookKind::Mitm}) {
        words[4] = pc;
        const HookSpec spec{{4, 4, WordCrc32(pc)}, 128, kind};
        HookBatch batch(backend, {&spec, 1});
        assert(batch.Wire() == Result::Unsupported);
    }
    // Redirect は先頭が PC 相対でも入れる（照合は同じ）。
    {
        words[4] = 0xE59F2018u; installed.clear();
        const HookSpec spec{{4, 4, WordCrc32(0xE59F2018u)}, 128, HookKind::Redirect};
        HookBatch batch(backend, {&spec, 1});
        assert(batch.Wire() == Result::Ok && installed.size() == 1);
        batch.Shutdown();
        const HookSpec wrong{{4, 4, WordCrc32(0xE59F2014u)}, 128, HookKind::Redirect};
        HookBatch mismatch(backend, {&wrong, 1});
        assert(mismatch.Wire() == Result::Unsupported);
    }
    // 何もしない命令（NOP）は、欄の値だけ見ると書き込み先が PC に見える。移しても安全なので入れる。
    for (auto kind : {HookKind::Hook, HookKind::Mitm}) {
        words[4] = 0xE320F000u; installed.clear();
        const HookSpec spec{{4, 4, WordCrc32(0xE320F000u)}, 128, kind};
        HookBatch batch(backend, {&spec, 1});
        assert(batch.Wire() == Result::Ok && installed.size() == 1);
    }
    for (std::uint32_t other : {0xE3A0F000u, 0xE320F003u, 0x0320F000u}) assert(PcRelativeInstruction(other)); // MOV pc・WFI・条件付き
    // 先に入った自分のフック・パッチの番地は、書き換えた後の語でなく元の語で照合する。
    {
        words = {{4, 0xE92D4010u}, {8, 0xE1A00000u}, {12, 0xE3A00001u}};
        const CodeCheck around[] = {{4, 4, WordCrc32(0xE92D4010u)}, {12, 4, WordCrc32(0xE3A00001u)}};
        const CodeCheck wrong[] = {{4, 4, WordCrc32(0xE92D4070u)}};
        const HookSpec first{{4, 4, WordCrc32(0xE92D4010u)}, 128, HookKind::Mitm};
        const auto verify = [&](std::span<const CodeCheck> checks) {
            const bool own = Pause();
            const bool ok = VerifyCode(backend, checks);
            Resume(own);
            return ok;
        };
        HookBatch batch(backend, {&first, 1}), second(backend, {&first, 1});
        const PatchMemory memory{Word, Write, Sync};
        const PatchWord patch_words[] = {{12, 0xE3A00000u, WordCrc32(0xE3A00001u)}};
        PatchSet patch(memory, patch_words);
        assert(batch.Wire() == Result::Ok && patch.Wire() == Result::Ok && patch.Set(true) == Result::Ok);
        words[4] = 0xEA000100u; // 実機では分岐に書き換わる
        assert(verify(around) && !verify(wrong));
        assert(second.Wire() == Result::Unsupported); // 同じ語への二重のフックは今までどおり断る
        patch.Shutdown();
        batch.Shutdown();
        assert(!verify(around)); // 手放した後は、今の語を見る
        words[4] = 0xE92D4010u;
        assert(verify(around));
    }
    assert(pauses == resumes);
}
