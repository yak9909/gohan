#pragma once
#include "game/hidden_icon_archive.hpp"
#include "game/map_picture.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

// マップエディターが出すアイテムの絵。要る物だけを裏で読み、開いている間だけ持つ。全部ゲームのスレッドから呼ぶ。
// ふつうの品はゲームの絵、木や花などの村の物体は gohan が持つ絵。どちらにも無い物は絵が無い。
namespace gohan::game::map {
class Icons {
  public:
    using Raw = std::array<std::uint8_t, IconBytes>; // GPU にそのまま貼れる形（ETC1A4、32 画素角）
    static constexpr unsigned Limit = 96, Batch = 24; // 持つ枚数の上限と、1 回に読む枚数
    static bool Wire(); // 番地の照合。合わなければ、ふつうの品の絵は出ない
    ~Icons() { Close(); }
    void Open(std::span<const std::uint8_t> hidden); // hidden: gohan が持つ絵の資源（空でもよい）。閉じるまで持っておく事
    void Close();
    // 絵。まだ読んでいなければ頼んで nullptr を返す。絵の無い物も nullptr。次の Step まで使える。
    const Sprite *Find(std::uint32_t item);
    // 絵の無い物は、ゲームと同じく葉の絵にする。
    const Raw *FindRaw(std::uint32_t item);
    void Step();                                     // 毎フレーム 1 回
    bool Named() const { return named_; }            // 木や花の絵が引けるようになった
    unsigned Revision() const { return revision_; }  // 絵が増えたら変わる
    // 地図を描き直す前に呼ぶ。上限に達したら、この後に使わなかった物から捨てる。moved: 出す物が変わった
    void Sweep(bool moved) { ++age_; if (moved) full_ = false; }
  private:
    struct Slot {
        std::uint32_t key = 0;
        std::unique_ptr<Raw> raw;
        std::unique_ptr<Sprite> sprite;
        unsigned used = 0;
        bool missing = false;
    };
    struct Job;
    static void Work(void *);
    static void Done(void *);
    static void Discard(void *);
    Slot *Get(std::uint32_t key);
    std::uint32_t KeyOf(std::uint32_t item) const; // 0 は絵なし
    Slot *Add(std::uint32_t key);
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> wanted_, asked_; // 頼む物と、読んでいる途中の物
    std::unique_ptr<items::HiddenIconArchive> hidden_;
    std::shared_ptr<Icons *> alive_; // 読んでいる間に閉じたら、結果を捨てる
    unsigned revision_ = 0, age_ = 1;
    bool full_ = false, named_ = false; // full_: 上限まで全部使っている。出す物が変わるまで頼まない。named_: ボツアイテムの表を読み終えた
    bool reading_ = false;
};
} // namespace gohan::game::map
