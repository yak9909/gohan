#pragma once
#include "core/feature.hpp"
#include "game/lyt/drawing.hpp"
#include "game/title_background.hpp"
#include "ui_parts.hpp"
#include <string_view>

namespace gohan::ui::renderer {
using game::lyt::Drawing;
using game::lyt::Font;
using game::lyt::Rect;
using game::lyt::Screen;
using game::lyt::Texture;
using Part = ui_data::Part;
enum class Result { Added, Empty, Full, Budget, Invalid, Truncated };

// 作成者が所有する 1 画面のフレーム。器を持つのは BasicCanvas（TopCanvas・BottomCanvas）。
// Begin で画面を選んでから描く。Begin の前は何も受け付けない（Invalid）。
// Commit 後も変更でき、共有された実体は書き換えない。
class Canvas {
  public:
    Result FillRect(Rect bounds, std::uint32_t color);
    Result FrameRect(Rect bounds, std::uint32_t color);
    Result Image(int x, int y, Rect source, unsigned scale = 1,
                 std::uint32_t color = 0xFFFFFFFFu, Texture texture = Texture::Ui);
    Result Image(int x, int y, Part part, unsigned scale = 1, std::uint32_t color = 0xFFFFFFFFu);
    // 固定する端・角は元画像の画素数。中央だけを伸ばす。
    Result NineSlice(Rect bounds, Rect source, int cap, unsigned scale = 1,
                     std::uint32_t color = 0xFFFFFFFFu);
    Result ThreeSliceHorizontal(Rect bounds, Rect source, int cap, unsigned scale = 1,
                                std::uint32_t color = 0xFFFFFFFFu);
    Result ThreeSliceVertical(Rect bounds, Rect source, int cap, unsigned scale = 1,
                              std::uint32_t color = 0xFFFFFFFFu);
    Result PartBox(Rect bounds, Part part, unsigned scale = 1, std::uint32_t color = 0xFFFFFFFFu);
    // 全画像を繰り返す独立したテクスチャ。Ui（部品をまとめたアトラス）は不可。
    Result Repeat(Rect bounds, Texture texture, int phaseX = 0, int phaseY = 0,
                  unsigned scale = 1, std::uint32_t color = 0xFFFFFFFFu);
    // ゲームのキーボードの空白のキーの絵。上下の頂点色を掛ける。絵を写し終えるまでは何も出ない。
    Result KeyPicture(Rect bounds, bool pressed, std::uint32_t top, std::uint32_t bottom);
    Result Text(int x, int y, std::string_view text, std::uint32_t color,
                unsigned scale = 1, Font font = Font::Main);
    // 入れ子は受け付けない。矩形・文字ともに同じ切り抜き範囲を保持する。
    bool BeginClip(Rect bounds);
    void EndClip();
    // 描いている画面（Begin で選んだ物）と、その器。Begin の前は Began() が false。
    bool Began() const { return header_ != nullptr; }
    Screen CurrentScreen() const { return screen_; }
    const game::lyt::ScreenHeader &Header() const { return View().header; }
    game::lyt::ScreenView View() const;

  protected:
    Canvas() = default;
    Canvas(const Canvas &) = delete;
    Canvas &operator=(const Canvas &) = delete;
    // 器を付けてから画面を選ぶ。器の容量を越える指示は Full。
    void Begin(Screen screen, game::lyt::ScreenHeader &header, game::lyt::Command *commands, std::size_t capacity);

  private:
    // 器は派生の BasicCanvas が持つ。指すのは Begin から（初期値を 0 にして .bss に置くため）。
    game::lyt::ScreenHeader *header_ = nullptr;
    game::lyt::Command *commands_ = nullptr;
    std::size_t capacity_ = 0;
    Screen screen_ = Screen::Top;
    Rect clip_{};
    bool clipped_ = false;
    game::lyt::Command *Next();
    Result Reserve(bool text, std::size_t characters) const;
    void Account(bool text, std::size_t characters);
    int FindSlot(std::size_t length) const;
    Result AddImage(Rect bounds, Rect source, Texture texture, unsigned scale,
                    std::uint32_t color, bool repeat);
    Result Slice(Rect bounds, Rect source, int cap, unsigned scale, std::uint32_t color, int mode);
};
template <std::size_t Capacity> class BasicCanvas final : public Canvas {
  public:
    void Begin(Screen screen) { Canvas::Begin(screen, drawing_, drawing_.commands, Capacity); }
    const game::lyt::BasicScreenDrawing<Capacity> &Data() const { return drawing_; }

  private:
    game::lyt::BasicScreenDrawing<Capacity> drawing_{};
};
// 上画面の容量（下画面にも使える）と、下画面だけの容量。
using TopCanvas = BasicCanvas<game::lyt::TopCommands>;
using BottomCanvas = BasicCanvas<game::lyt::BottomCommands>;

// UTF-8 の先頭から最大 RendererChars 字。非対応の字は幅にも含めない。
// Font::Game の scale は GameFontScaleUnit 分の 1 単位（225 で 0.5625 倍）。書体を借りられなければ 0。
int MeasureText(std::string_view text, unsigned scale = 1, Font font = Font::Main);
int TextHeight(unsigned scale = 1, Font font = Font::Main);
// Main の字は、ゲームの通常の書体の 0.5625×scale 倍で描く。製品では書体を借りられない間は描かない
// （幅は 0）。PC のプレビューと試験だけ、代役のアトラスの美咲ゴシック第2 で描く。
const game::lyt::FontResource &Fonts();
// 窓の地と帯の150コマを用意する（ROM の読み込みと合成。実機で数秒かかる）。
// 実機では描画の部品が、ゲームより低い優先度の専用のスレッドで一度だけ呼ぶ。Fonts() 自体は I/O しない。
void PrepareTitleBackground();
// PrepareTitleBackground が済んだか。済むまで描画の部品を導入しない。
bool TitleBackgroundPrepared();
// 不変のアトラスからコマ番号に対応する参照範囲を選ぶ。合成・転送は行わない。
void StepTitleAnimation(std::uint32_t frame, Drawing &drawing);
const game::titlebg::Sources *TitleBackgroundSources();
const game::lyt::TextureResource &TitleBackgroundImage(unsigned index);
const char *TitleBackgroundStatusText();
const char *BackgroundAllocationStatusText();
const char *MemoryStatusText();

enum class Status { Stopped, Waiting, Ready, WrongTitle, Unreadable, Mismatch,
                    MissingBindings, PresentFailed, ResourceFailed, Stopping };
// 描画を使う側。どれか一つでも要求している間は導入し、全員が取り下げると取り外す。
enum class Client : unsigned { Default, Menu, Count };
// メニューのスレッドから。競合した場合は false を返すので次回再試行する。
// 引数一つの版は Client::Default の要求。
bool SetEnabled(bool enabled);
bool SetEnabled(Client client, bool enabled);
// 確定は画面ごとに置き換わる（もう一方の画面を使う別の呼び出し元の確定に触れない）。
// 引数一つの版は Canvas が描いている画面を確定する。screen を指す版は、その画面を描いていなければ false。
bool Commit(const Canvas &canvas);
bool Commit(const Canvas &canvas, Screen screen);
Status ReadStatus();
const char *StatusText();
const core::Feature &RendererFeature();
} // namespace gohan::ui::renderer
