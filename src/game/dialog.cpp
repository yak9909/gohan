#include "game/dialog.hpp"
#include "game/heap.hpp"
#include "game/hook_batch.hpp"
#include "game/script_text.hpp"
#include <algorithm>
#include <cstring>

namespace gohan::game {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
using Address = std::uintptr_t;
constexpr Address Construct = 0x001AA458, LoadArc = 0x001A9E7C, Assemble = 0x001A9884, UpdateWindow = 0x001A9DA8, ChangeState = 0x008160A4, Release = 0x001A9C90, Destruct = 0x001AA614,
                  ReleaseTouch = 0x002F6E40, DecidedKind = 0x0071E37C, ResetArguments = 0x006D1AB4, ResetScript = 0x001A9858, EmitText = 0x005D600C, ShowText = 0x005D6074;
constexpr std::uint32_t Idle = 0x001A7ED4, Entering = 0x001A8110, Leaving = 0x001A84A0; // 状態ごとの処理
constexpr CodeCheck Checks[] = {{Construct, 16, 0x7CE1B942}, {LoadArc, 16, 0xD0959E62}, {Assemble, 16, 0x843FDE66}, {UpdateWindow, 16, 0xC82E5AC3}, {ChangeState, 16, 0x87767A63},
                                {Release, 16, 0x87E1BD0F}, {Destruct, 16, 0x05DC812F}, {ReleaseTouch, 16, 0x83A8CE44}, {DecidedKind, 16, 0xEDFE1D25}, {ResetArguments, 16, 0xEE5956A7},
                                {ResetScript, 16, 0xAA5E2884}, {EmitText, 16, 0x583DA630}, {ShowText, 16, 0x14AC4513}, {Idle, 16, 0xB1385BD5}, {Entering, 16, 0x6648AE07}, {Leaving, 16, 0x16D1DBD8}};
// 窓の引数（ボタンの数・音・差し込みなど）と、台本の番号と結果。ゲームはこの 2 つの塊と g_MenuInputResult で窓とやり取りする。
constexpr Address Arguments = 0x0098656C, Script = 0x009A5048;
constexpr unsigned ArgumentBytes = 60, ScriptBytes = 28;
constexpr Address WaitIcons = 0x009484C8, ButtonArc = 0x009A5134; // 窓が借りる、起動の時からある資源
constexpr unsigned WaitIconArc = 52 + 556;
constexpr unsigned Calc = 12, TextBox = 36, WindowPriority = 4144 + 12, Buttons = 6224, ShadeShown = 6236; // 窓の中の場所
constexpr unsigned ButtonList = 264, ButtonBytes = 1304, ButtonWord = 1028;
constexpr unsigned ButtonTarget = 204, MenuTarget = 508; // A と B は、メニューの「今の操作先」がこのボタンの番号と同じ時だけ効く
bool ready = false;

// 窓の処理の間だけ、引数の塊を自分の物に替える。ゲームが窓を出していなくても、残っている値に左右されない。
class Borrowed {
  public:
    explicit Borrowed(std::uint8_t &result) : result_(result) {
        std::memcpy(arguments_, reinterpret_cast<const void *>(Arguments), ArgumentBytes);
        std::memcpy(script_, reinterpret_cast<const void *>(Script), ScriptBytes);
        reinterpret_cast<void *(*)()>(ResetArguments)();
        reinterpret_cast<void *(*)(Address)>(ResetScript)(Script);
        *reinterpret_cast<std::uint8_t *>(Arguments) = 1; // ボタン 2 つ
        was_ = Result();
        Result() = result_;
    }
    ~Borrowed() {
        result_ = Result();
        Result() = was_;
        std::memcpy(reinterpret_cast<void *>(Arguments), arguments_, ArgumentBytes);
        std::memcpy(reinterpret_cast<void *>(Script), script_, ScriptBytes);
    }
    Borrowed(const Borrowed &) = delete;
    Borrowed &operator=(const Borrowed &) = delete;
  private:
    static std::uint8_t &Result() { return *reinterpret_cast<std::uint8_t *>(g_MenuInputResult_addr); }
    std::uint8_t &result_;
    std::uint8_t arguments_[ArgumentBytes], script_[ScriptBytes], was_ = 0;
};
// ゲームの「文字列の入れ物」の代わり。文を流す処理は、4 つ目の関数で中身を受け取るだけ。
struct Word {
    const void *const *table;
    const char16_t *text;
};
const char16_t *WordText(const Word *word) { return word->text; }
template <class T> T Method(const void *object, unsigned index) { return reinterpret_cast<T>((*static_cast<const Address *const *>(object))[index]); }
} // namespace

bool Dialog::Wire() { return ready = VerifyNative(Checks); }
Dialog::Load Dialog::LoadStep(std::uint8_t priority) {
    if (built_) return Load::Ready;
    const auto icons = *reinterpret_cast<const Address *>(WaitIcons);
    if (!ready || !icons || !*reinterpret_cast<const std::uint32_t *>(icons + WaitIconArc) || !*reinterpret_cast<const std::uint32_t *>(ButtonArc)) return Load::Failed;
    if (!made_) {
        reinterpret_cast<void *(*)(void *)>(Construct)(window_);
        made_ = true;
    }
    const Borrowed scope(result_);
    if (!reinterpret_cast<int (*)(void *)>(LoadArc)(window_)) return Load::Pending;
    if (!At<Address>(Buttons)) return Load::Failed;
    reinterpret_cast<int (*)(void *)>(Assemble)(window_);
    built_ = true; // ここから先は、失敗しても Reset がゲームの後片付けを通す
    body_ = CALL(SsysMaLayoutNode_FindPane)(Layout(), "N_anime_00");
    if (!body_) { Reset(); return Load::Failed; }
    std::copy_n(body_->translate, 3, home_.translate);
    std::copy_n(body_->rotate, 3, home_.rotate);
    At<std::uint8_t>(WindowPriority) = priority;
    return Load::Ready;
}
// ゲームが番号から文を入れるのと同じ場所へ入れる。出す時に、ゲームがボタンの文字欄へ流す。
void Dialog::Label(unsigned button, std::u16string_view text) {
    auto *word = reinterpret_cast<void *>(*reinterpret_cast<const Address *>(At<Address>(Buttons) + ButtonList) + button * ButtonBytes + ButtonWord);
    auto *to = Method<char16_t *(*)(void *)>(word, 2)(word);
    const int room = Method<int (*)(void *)>(word, 4)(word);
    Method<void (*)(void *)>(word, 7)(word); // 空にする
    if (!to || room < 1) return;
    const auto n = std::min(text.size(), std::size_t(room - 1));
    std::copy_n(text.data(), n, to);
    to[n] = 0;
}
void Dialog::Open(std::u16string_view text, std::u16string_view no, std::u16string_view yes) {
    if (!built_ || Busy()) return;
    result_ = 2;
    const Borrowed scope(result_);
    Label(0, no);
    Label(1, yes);
    // 出し直す時の手順。前に決めた印と触れた形を消してから、文を流す。
    auto *buttons = reinterpret_cast<void *>(At<Address>(Buttons));
    reinterpret_cast<int (*)(void *)>(ReleaseTouch)(buttons);
    CALL(ButtonActionControl_ClearDecided)(buttons);
    const auto marked = ScriptText(text);
    const void *const table[] = {nullptr, nullptr, nullptr, reinterpret_cast<const void *>(WordText)};
    const Word word{table, marked.c_str()};
    void *box = At<void *>(TextBox);
    reinterpret_cast<int (*)(void *, const Word *)>(EmitText)(box, &word);
    reinterpret_cast<void *(*)(void *)>(ShowText)(box);
    // 左のボタンの消え方は、窓を下げて傾ける。出る動きはそれを戻さない（ゲームは窓を毎回作り直す）ので、組んだ時の形に戻す。
    std::copy_n(home_.translate, 3, body_->translate);
    std::copy_n(home_.rotate, 3, body_->rotate);
    body_->flags &= std::uint8_t(~0x30u); // 行列を計算し直させる
    CALL(vc_ACSYSTEM_DATA2)(Layout());
    At<std::uint8_t>(ShadeShown) = 0; // 暗い幕も、初めから出す
    reinterpret_cast<void *(*)(void *, std::uint32_t, int)>(ChangeState)(window_, Entering, 0);
    input_.Begin();
    answer_ = Answer::None;
    dismiss_ = false;
    stage_ = Stage::In;
}
void Dialog::Leave() {
    reinterpret_cast<void *(*)(void *, std::uint32_t, int)>(ChangeState)(window_, Leaving, 0); // 消え方は result_ で変わる
    stage_ = Stage::Out;
}
void Dialog::Dismiss() {
    answer_ = Answer::None;
    dismiss_ = true;
}
Dialog::Answer Dialog::TakeAnswer() {
    if (Busy()) return Answer::None;
    const auto answer = answer_;
    answer_ = Answer::None;
    return answer;
}
void Dialog::Step() {
    if (!Busy()) return;
    const Borrowed scope(result_);
    const bool idle = At<std::uint32_t>(Calc) == Idle;
    auto *buttons = reinterpret_cast<void *>(At<Address>(Buttons));
    if (stage_ == Stage::In && idle) stage_ = Stage::Wait;
    else if (stage_ == Stage::Out && idle) { stage_ = Stage::Closed; return; }
    if (stage_ == Stage::Wait) {
        auto &result = *reinterpret_cast<std::uint8_t *>(g_MenuInputResult_addr);
        if (dismiss_) { result = 1; Leave(); }
        else if (CALL(ButtonActionControl_IsDecided)(buttons)) {
            result = std::uint8_t(reinterpret_cast<int (*)(void *)>(DecidedKind)(buttons));
            answer_ = result == 1 ? Answer::Yes : Answer::No;
            Leave();
        }
    }
    const auto menu = *reinterpret_cast<const Address *>(g_BsMenuMgr_addr);
    WriteLog<1> target; // 持ち物の選択や一覧の後は、そちらの番号が残っている
    if (menu) target.Write(reinterpret_cast<std::uint8_t *>(menu + MenuTarget), *reinterpret_cast<const std::uint8_t *>(At<Address>(Buttons) + ButtonTarget));
    input_.Run([this] { reinterpret_cast<void (*)(void *)>(UpdateWindow)(window_); });
    target.Restore();
}
void Dialog::Draw() { if (built_ && Busy()) LinkLowerLayout(Layout()); else Detach(); }
void Dialog::Detach() { if (made_) UnlinkLayout(Layout()); }
void Dialog::Reset() {
    if (made_) {
        const Borrowed scope(result_);
        if (built_) reinterpret_cast<int (*)(void *)>(Release)(window_);
        reinterpret_cast<int (*)(void *)>(Destruct)(window_);
    }
    std::fill(std::begin(window_), std::end(window_), std::uint8_t(0));
    body_ = nullptr;
    made_ = built_ = dismiss_ = false;
    stage_ = Stage::Closed;
    answer_ = Answer::None;
}
#undef CALL
} // namespace gohan::game
