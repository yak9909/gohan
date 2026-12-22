#pragma once
#include "game/generated/api.hpp"
#include <cstddef>
#include <cstdint>
#include <span>

// 入力欄の「読み」を候補に替え、選び直し・取り消しを見届ける。ゲームの関数は Calls で受け、PC で試験できる。
// 入れた候補はゲーム自身の未確定の字として置く。飾り・Enter の確定・カーソル移動の確定はゲームの処理のまま効く。
// 全部ゲームのスレッド。
namespace gohan::game::chat {
inline constexpr std::size_t ReadingLimit = 32;   // 普通のチャットの最大の字数
inline constexpr std::size_t CandidateLimit = 55;

struct ConversionCalls {
    bool (*valid)(const void *address);
    void (*remove)(generated::TextManager *tm, int position, int count);
    int (*insert)(generated::TextManager *tm, char16_t ch, int position); // 入らなければ 0
    void (*finish_key)(generated::TextManager *tm);                       // 携帯配列の入力の途中を確定する
};
class Conversion {
  public:
    enum class State { Idle, Reading, Chosen }; // 無し / 読みを取った / 候補を入れた
    enum class Start { Ok, NoTarget, TooLong, NoField };
    // 字の入力の前の様子。After に渡す。
    struct Typed {
        int length = 0, cursor = 0, pending = 0, anchor = 0, passed = 0;
        bool selecting = false, session = false, valid = false;
        bool compose = false, replacing = false; // かなを未確定にする / 選択範囲を置き換える
        int keep = 0;                            // その前からの未確定の字数
        char16_t previous = 0;
    };
    // 字を打ったキー。compose はコンポジション、katakana はカタカナの入力が有効。
    struct Key { bool kana = false, romaji = false, compose = false, katakana = false; };
    explicit Conversion(const ConversionCalls &calls) : calls_(calls) {}

    // 変換の対象（未確定の字、無ければ選択範囲）の指紋。対象が無ければ 0。
    std::uint32_t TargetKey(const generated::TextManager *tm) const;
    Start Begin(generated::TextManager *tm);
    // 候補を入れる。入り切らなければ読みへ戻す。
    void Apply(generated::TextManager *tm, std::span<const char16_t> text);
    // 変換をやめる。入れた候補は確定する（未確定のまま残すと、次のローマ字の変換が読み直す）。
    void End(generated::TextManager *tm);
    // End に加えて、かなで作った未確定も確定する。以後は字の入力を見届けない。
    void Release(generated::TextManager *tm);
    // 確定・カーソル移動などで対象が変わっていたら終える。
    void Refresh(const generated::TextManager *tm);
    Typed Before(generated::TextManager *tm, char16_t ch, Key key);
    void After(generated::TextManager *tm, const Typed &before, bool entered);
    // 候補を入れた後なら読みへ戻して true（元の処理を呼ばない）。
    bool Backspace(generated::TextManager *tm);
    // 今の未確定が、かなの配列や選択範囲で作った物。ゲームの後退の前に取り、後で Track に渡して追い続ける。
    bool Composed(const generated::TextManager *tm) const;
    void Track(const generated::TextManager *tm, bool composed);

    // 全体が選択されている。
    bool AllSelected(const generated::TextManager *tm) const;
    // ←（-1）・→（1）で移る位置。選択中なら、その端。
    static int StepPosition(const generated::TextManager *tm, int direction);

    State Current() const { return state_; }
    bool Applied() const { return state_ == State::Chosen && applied_; } // 候補が入り切った
    std::span<const char16_t> Reading() const { return {reading_, reading_length_}; }
    bool TakeReverted() { const bool value = reverted_; reverted_ = false; return value; }
    bool Sane(const generated::TextManager *tm) const;

  private:
    bool Consistent(const generated::TextManager *tm) const;
    bool Replace(generated::TextManager *tm, std::span<const char16_t> text);
    ConversionCalls calls_;
    State state_ = State::Idle;
    bool applied_ = false;   // 入力欄にあるのが候補（読みでない）
    bool selection_ = false; // 対象が選択範囲で、まだ未確定にしていない
    bool reverted_ = false;
    bool composed_reading_ = false; // 読みが Composed か選択範囲
    int start_ = 0, length_ = 0;
    const generated::TextManager *owner_ = nullptr;
    // かなで作った未確定。ローマ字の入力は未確定の字をローマ字として変換し直すので、これだけは先に確定する。
    const generated::TextManager *composed_ = nullptr;
    int composed_cursor_ = 0, composed_length_ = 0;
    char16_t reading_[ReadingLimit]{};
    std::size_t reading_length_ = 0;
};
} // namespace gohan::game::chat
