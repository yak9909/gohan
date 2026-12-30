#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace gohan::features::reactions_unlocks {
enum class Kind { None, Machine, Catalog, Songs, Book, Boat };
enum class Category { Insects, Fish, Seafood, All };
enum class Stage { Idle, Category, Operation, Confirm, Commit };
enum class Next { Cancel, More, Apply };
struct Rows {
    std::array<std::u16string_view, 6> lines{};
    unsigned count = 0;
    int Cancel() const { return static_cast<int>(count) - 1; }
};
class Flow {
  public:
    void Begin(Kind kind) {
        kind_ = kind; category_ = Category::All; fill_ = true;
        stage_ = kind == Kind::Book ? Stage::Category : kind == Kind::Songs ? Stage::Operation :
                 kind != Kind::None ? Stage::Confirm : Stage::Idle;
    }
    void Reset() { Begin(Kind::None); }
    Kind Selected() const { return kind_; }
    Category BookCategory() const { return category_; }
    bool Fill() const { return fill_; }
    Stage At() const { return stage_; }
    Rows Describe() const {
        if (stage_ == Stage::Category) return {{{u"虫", u"魚", u"海の幸", u"全図鑑", u"やめる"}}, 5};
        if (stage_ == Stage::Operation) return {{{u"全登録", u"全消去", u"やめる"}}, 3};
        if (stage_ != Stage::Confirm) return {};
        std::u16string_view text;
        switch (kind_) {
        case Kind::Machine: text = u"村と自分のミシン解放"; break;
        case Kind::Catalog: text = u"自分のカタログを全解放"; break;
        case Kind::Boat: text = u"かっぺいの船を解放"; break;
        case Kind::Songs: text = fill_ ? u"91曲をすべて登録" : u"91曲の登録を全消去"; break;
        case Kind::Book:
            switch (category_) {
            case Category::Insects: text = fill_ ? u"虫72種を全登録" : u"虫の登録とサイズを消す"; break;
            case Category::Fish: text = fill_ ? u"魚72種を全登録" : u"魚の登録とサイズを消す"; break;
            case Category::Seafood: text = fill_ ? u"海の幸30種を全登録" : u"海の幸の登録とサイズを消す"; break;
            case Category::All: text = fill_ ? u"全174種を登録" : u"全図鑑とサイズを消す"; break;
            }
            break;
        default: return {};
        }
        return {{{text, u"やめる"}}, 2};
    }
    Next Decide(int row) {
        const auto rows = Describe();
        if (row < 0 || row >= rows.Cancel()) { Reset(); return Next::Cancel; }
        if (stage_ == Stage::Category) {
            constexpr Category order[]{Category::Insects, Category::Fish, Category::Seafood, Category::All};
            category_ = order[row]; stage_ = Stage::Operation; return Next::More;
        }
        if (stage_ == Stage::Operation) {
            fill_ = row == 0; stage_ = Stage::Confirm; return Next::More;
        }
        if (stage_ == Stage::Confirm && row == 0) { stage_ = Stage::Commit; return Next::Apply; }
        Reset(); return Next::Cancel;
    }
  private:
    Kind kind_ = Kind::None;
    Category category_ = Category::All;
    Stage stage_ = Stage::Idle;
    bool fill_ = true;
};
} // namespace gohan::features::reactions_unlocks