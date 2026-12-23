#pragma once
#include "game/generated/api.hpp"
#include <cstddef>
#include <cstdint>

namespace gohan::game::lyt {
// ゲームのキーボードの空白のキーの絵（通常・押下）の写し。元の絵はキー配列を切り替えると消えるので、描画の常駐の領域へ
// 1 回だけ写し、領域を返すまで書き換えない。ゲームのスレッド専用。
class KeyPictures {
  public:
    static constexpr unsigned Count = 2;
    // 元の絵。address は物理番地。形式はゲームの Layout の番号。
    struct Source {
        std::uint32_t address = 0;
        std::uint16_t image_width = 0, image_height = 0, texture_width = 0, texture_height = 0;
        std::uint8_t format = 0;
    };
    using Flush = bool (*)(void *, std::size_t);
    using Physical = std::uint32_t (*)(const void *);
    // 物理番地の範囲を CPU で読む番地。読めなければ nullptr。
    using Pixels = const void *(*)(std::uint32_t physical, std::size_t bytes);
    using Prepare = void (*)(generated::NwLytTexMap *);
    bool Bind(void *memory, std::size_t bytes, Flush flush, Physical physical);
    void Unbind();
    bool Bound() const { return memory_ != nullptr; }
    bool Ready() const { return ready_; }
    // 両方写せた時だけ Ready になる。1 度 Ready になった後は何もしない。
    bool Store(const Source (&sources)[Count], Pixels pixels, Prepare prepare);
    const generated::NwLytTexMap &Map(unsigned index) const { return maps_[index]; }

  private:
    std::uint8_t *memory_ = nullptr;
    std::size_t bytes_ = 0;
    Flush flush_ = nullptr;
    Physical physical_ = nullptr;
    bool ready_ = false;
    alignas(8) generated::NwLytTexMap maps_[Count]{};
};
KeyPictures &SharedKeyPictures();
} // namespace gohan::game::lyt
