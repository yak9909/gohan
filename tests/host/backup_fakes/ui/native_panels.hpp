#pragma once
#include "ui/lists/list_model.hpp"
#include <cstdint>
#include <string>
#include <vector>
// 長い一覧の代役。片付くまでのフレームを試験が進める。
namespace gohan::ui::native_panels {
struct ListFake {
    bool used = false, leaving = false, refuse = false;
    std::uint32_t generation = 0;
    int decision = -1;
    std::vector<lists::Row> rows;
    bool InUse() const { return used; }
    std::uint32_t Generation() const { return generation; }
    bool Show(std::vector<lists::Row> next, std::string, bool) {
        if (refuse || next.empty()) return false;
        rows = std::move(next); used = true; leaving = false; decision = -1; ++generation;
        return true;
    }
    void Close() { leaving = true; }
    int TakeDecision() { const int d = decision; decision = -1; return d; }
};
struct ChoiceFake { bool InUse() const { return false; } };
inline ListFake &Catalog() { static ListFake p; return p; }
inline ChoiceFake &Choices() { static ChoiceFake p; return p; }
} // namespace gohan::ui::native_panels
