#pragma once
#include "core/files.hpp"
#include <cstdint>
#include <span>

// 家具リストの品の並び（SD の common/hhd_items.bin）。窓 → 上段のタブ → 小分類 → 品。
namespace gohan::game::room_items {
// 窓の種類。値はファイルの番号と同じ。
enum class Window : std::uint8_t { Furniture = 1, Wall = 2, Surface = 4 };
inline constexpr std::size_t FileLimit = 0x10000;
inline constexpr unsigned PerPage = 15;

struct Item { std::uint16_t icon, id; }; // 絵の番号と、置く品の番号
struct Kind {
    std::uint16_t first, count;
    char icon[32]; // 部品の中の絵の名前
    unsigned Pages() const { return count ? (count + PerPage - 1) / PerPage : 1; }
};
struct Tab {
    std::uint8_t window, index;
    std::uint16_t first_kind, kind_count, reserved;
};
// 小分類と、その中のページ。
struct Place { int kind = -1; unsigned page = 0; };

class Table {
  public:
    // 中身を検査してから持つ。壊れていれば空のまま false。
    bool Load(core::files::Buffer &&file);
    explicit operator bool() const { return bool(file_); }
    const Tab *Find(Window window, unsigned index) const;
    std::span<const Kind> Kinds(const Tab &tab) const { return {kinds_ + tab.first_kind, tab.kind_count}; }
    unsigned Pages(const Tab &tab) const; // 小分類を全部つないだページの数
    Place Locate(const Tab &tab, int page) const;
    unsigned FirstPage(const Tab &tab, int kind) const;
    const Item *At(const Tab &tab, int page, unsigned cell) const; // 無いマスは nullptr
  private:
    core::files::Buffer file_;
    const Tab *tabs_ = nullptr;
    const Kind *kinds_ = nullptr;
    const Item *items_ = nullptr;
    unsigned tab_count_ = 0;
};
} // namespace gohan::game::room_items
