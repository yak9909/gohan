#include "game/pocket_trash.hpp"
#include "game/game_sound.hpp"
#include "game/hhd_trash.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/lyt/side_arrows.hpp"
#include "game/pocket_discard.hpp"
#include "game/pocket_screen.hpp"
#include "game/pocket_select.hpp"
#include "game/pocket_trash_rules.hpp"
#include <CTRPluginFramework.hpp>
#include <cstring>

// ゴミ箱は、ゲームの「掴んで落とす」部品（group と node）を 1 組作って持ち物のドラッグの制御へ足す。
// 落とし先の判定・掴みの片付けはゲームが行い、こちらは落とし先が自分の node だった時だけ持ち物を空にする。
namespace gohan::game::pocket_trash {
namespace {
using namespace generated;
using Screen = BsMenuItem;
using Control = AcnlDragControlPrefixF010;
using Node = AcnlPartsDragNodeF012;
using Group = AcnlDragIconGroupF012;
using Player = AcnlPlayerInventoryFinanceF010;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
static_assert(offsetof(Screen, item_drag_window) == 7872 && offsetof(Screen, drag_icon_control) == 41392);
static_assert(offsetof(Control, source) == 180 && offsetof(Control, groups) == 228 && offsetof(Control, dragging) == 248 &&
              offsetof(Control, target) == 260);
static_assert(sizeof(Node) == 304 && sizeof(Group) == 320 && offsetof(Group, registry) == 12 &&
              offsetof(Group, can_start_drag) == 317);
static_assert(offsetof(ButtonActionNode, enabled) == 217 && offsetof(SsysMaLayoutNode, draw_info) == 48 &&
              offsetof(SsysMaLayoutNode, animation_flags) == 252);
// 持ち物の画面の中: 背景の Layout、手紙の部品、組み立ての段。
constexpr unsigned BackgroundLayout = 7872 + 36, LetterPart = 41768, BuildStage = 41780;
constexpr std::uint8_t BuiltStage = 5;
// 手紙の部品の中: Layout、隠すペイン、手紙のボタン（+12 が当たりのペイン）、手紙の一覧を開いている旗。
constexpr unsigned LetterLayout = 600, LetterRoot = 632, LetterButton = 8664, LetterOpen = 9288;
constexpr unsigned ButtonHitPane = 12;
constexpr unsigned NodeFlag221 = 221;        // ボタンの部品の 1 B（ゴミ箱では 0 にする）
constexpr std::uint8_t ForceMatrix = 4;      // 描画の情報の旗: 見えないペインの子の行列も計算する
constexpr std::uint8_t Priority = 0x84;      // 持ち物の背景（0x83）の前
constexpr unsigned ShortcutNone = 19;
constexpr std::uint32_t MenuInTransition = 0x20;
constexpr std::uint16_t EmptyItem = 0x7FFE;
constexpr unsigned RetryFrames = 30, RetireFrames = 3;
constexpr std::uint32_t SoundOver = 0x0100080B, SoundThrow = 0x01000962, SoundDeleteAll = 0x01000393, SoundPlain = 0x0100038E, SoundCancel = 0x01000392;
// ゴミ箱を押した時の窓の行と、行ごとにする事。
enum class Act : std::uint8_t { None, Choose, All };
constexpr ChoiceWindow::Row Rows[] = {{u"捨てるものをえらぶ", SoundPlain}, {u"全て削除", SoundDeleteAll}, {u"やめる", SoundCancel}};
constexpr Act Acts[] = {Act::Choose, Act::All, Act::None};

constexpr int GroundTarget = 18; // 落とし先の番号: 地面
bool wired = false, enabled = false;
GroundDrop ground_drop = nullptr;
HhdTrash trash;
ConfirmChoice confirm;
bool choosing = false, build_failed = false;
Player *choice_player = nullptr;
bool refused = false;
std::uint16_t waiting_throw = 0; // 選び終えて、ゴミ箱が出るのを待っている枠
alignas(8) std::uint8_t node_storage[sizeof(Node)], group_storage[sizeof(Group)];
bool node_made = false, group_made = false;
// 今の持ち物の画面へ足している間の控え。
Screen *linked = nullptr;
NwLytPane *hidden_pane = nullptr;
bool hidden_was_visible = false, hover = false;
std::uint8_t letter_was_enabled = 0;
unsigned idle_frames = 0, retry_frames = 0;
float center_x = 0, center_y = 0;
// 左右の矢印と、今出している物。持ち物を開き直しても続く。
lyt::SideArrows arrows;
ArrowPress press;
Page page = Page::Trash;
bool letter_shifted = false;

Node *OwnNode() { return reinterpret_cast<Node *>(node_storage); }
Group *OwnGroup() { return reinterpret_cast<Group *>(group_storage); }
bool IsOwn(const void *node) { return node == node_storage; }
template <class T> T &At(void *base, unsigned offset) {
    return *reinterpret_cast<T *>(static_cast<std::uint8_t *>(base) + offset);
}
void *Letter(Screen *screen) {
    void *letter = At<void *>(screen, LetterPart);
    return memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(letter)) ? letter : nullptr;
}
Player *CurrentPlayer() {
    const auto address = reinterpret_cast<std::uintptr_t>(reinterpret_cast<Player *(*)()>(Save_GetCurrentPlayer_addr)());
    return memory::IsHeapPointer(address) ? reinterpret_cast<Player *>(address) : nullptr;
}
void EmptyPocket(Screen *screen, Player &player, unsigned slot) {
    const std::uint32_t word = EmptyItem;
    std::memcpy(&player.pocket[slot], &word, sizeof(word));
    player.pocket_flags[slot] = 0;
    reinterpret_cast<int (*)(void *, unsigned)>(vc_LOADICON_addr)(screen->item_drag_window, slot);
}
int FinishDrag(Control *control) {
    // フックの戻り値はゲームの処理が r0 に残した値をそのまま返す。
    return reinterpret_cast<int (*)(Control *, int, unsigned)>(DragIconControl_FinishDrag_addr)(control, 1, 0);
}
void Remove(void *list, void *entry) {
    CALL(SeadList_Remove)(static_cast<AcnlMenuScreenListF006 *>(list), static_cast<AcnlMenuScreenNodeF006 *>(entry));
}

// 手紙のボタンを元へ戻し、自分の部品を持ち物の画面から外す。
// 足した画面は、ゲームの「今の画面」から外れた後も、破棄のフックが控えを消すまで生きている。
void Unlink() {
    if (linked) {
        auto *control = &linked->drag_icon_control;
        if (IsOwn(control->source) || IsOwn(control->target)) {
            const auto *vt = static_cast<const std::uintptr_t *>(control->nodes.vptr);
            reinterpret_cast<void (*)(Control *)>(vt[3])(control); // 掴みをやめる
        }
        Remove(&control->nodes, OwnNode());
        Remove(&control->groups, &OwnGroup()->registry);
        if (hidden_pane) lyt::SetVisible(hidden_pane, hidden_was_visible);
        if (void *letter = Letter(linked)) At<std::uint8_t>(letter, LetterButton + 217) = letter_was_enabled;
    }
    linked = nullptr;
    hidden_pane = nullptr;
    hover = false;
}
void Free() {
    trash.Detach();
    // 部品の破棄（仮想表の先頭）。部品が持つアニメは Layout より先に外れる。
    const auto destroy = [](void *object) { (**reinterpret_cast<void (***)(void *)>(object))(object); };
    if (node_made) destroy(node_storage);
    if (group_made) destroy(group_storage);
    node_made = group_made = false;
    trash.Reset();
}
bool BuildParts() {
    if (trash.Ready() && node_made && group_made) return true;
    const auto &file = SharedTrashFile().Data();
    if (!HhdTrash::HasRoom(file) || !trash.Build(file, Priority)) return false;
    CALL(DragIconGroup_Ctor)(reinterpret_cast<AcnlDragIconGroupF010 *>(group_storage));
    group_made = true;
    CALL(PartsDragIconNode_Ctor)(reinterpret_cast<AcnlPartsDragNodeF010 *>(node_storage));
    node_made = true;
    // 1 番目 = 資源の器、2 番目 = Layout。残り（ペイン・アニメの名前）は無し。
    const std::uint32_t setup[11] = {static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(trash.Arc().Reader())),
                                     static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(trash.Layout().Node()))};
    reinterpret_cast<void (*)(Group *, const std::uint32_t *)>(DragIconGroup_Setup_addr)(OwnGroup(), setup);
    OwnGroup()->can_start_drag = 0; // ゴミ箱自身は掴めない。押すことと品を受け取ることは残す
    alignas(8) AcnlButtonNodeSetupF011 button{};
    button.hit_pane = trash.HitPane();
    button.index = ShortcutNone;
    CALL(ButtonActionNode_SetPanes)(node_storage, &button);
    CALL(DragIconGroup_AddNode)(OwnGroup(), OwnNode(), nullptr);
    reinterpret_cast<ButtonActionNode *>(node_storage)->enabled = 1;
    node_storage[NodeFlag221] = 0;
    return true;
}
bool Link(Screen *screen, void *letter) {
    if (linked) return true;
    auto *pane = At<NwLytPane *>(letter, LetterRoot);
    if (!pane) return false;
    hidden_pane = pane;
    hidden_was_visible = (pane->flags & 1u) != 0;
    letter_was_enabled = At<std::uint8_t>(letter, LetterButton + 217);
    // 足す関数は group の node を制御へ移す。前の画面で移した後なら、空の group へ node を戻してから足す。
    if (!OwnGroup()->nodes.head)
        CALL(SeadList_PushBack)(&OwnGroup()->nodes, reinterpret_cast<AcnlMenuScreenNodeF006 *>(node_storage));
    CALL(DragIconControl_AppendIconGroup)(&screen->drag_icon_control, reinterpret_cast<AcnlDragIconGroupF010 *>(group_storage));
    linked = screen;
    trash.Play(HhdTrash::Motion::In);
    return true;
}
// 手紙のボタンの真ん中。
void Measure(NwLytPane *letter_hit) {
    alignas(8) AcnlUiRectF005 rect;
    CALL(nwlyt_Pane_GetLocalRect)(&rect, letter_hit);
    alignas(8) const AcnlUiPoint3F005 middle{(rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f, 0.0f};
    alignas(8) AcnlUiPoint3F005 world;
    CALL(Mtx34_TransformPoint)(&world, reinterpret_cast<const AcnlUiMtx34F005 *>(&letter_hit->global_mtx), &middle);
    center_x = world.x;
    center_y = world.y;
}
// 手紙のボタンを隠し、その真ん中へゴミ箱を置く。
void Follow(Screen *screen, void *letter, NwLytPane *letter_hit) {
    // 不透明度は子へ継がれないペインがあるので、可視の旗で手紙の部品ごと止める。
    At<std::uint8_t>(letter, LetterButton + 217) = 0;
    lyt::SetVisible(hidden_pane, false);
    // 見えないペインの子は行列も計算されない。入場の途中の位置が残らないよう、計算させて親の移動に付いて動かす。
    auto *background = &At<SsysMaLayoutNode>(screen, BackgroundLayout);
    auto *layout = &At<SsysMaLayoutNode>(letter, LetterLayout);
    CALL(nw_lyt_Layout_AnimatePanes)(reinterpret_cast<std::uint8_t *>(layout) + 16, layout->animation_flags & ~1u);
    const std::uint8_t saved = background->draw_info.flags;
    background->draw_info.flags = saved | ForceMatrix;
    CALL(vc_ACSYSTEM_DATA2)(background);
    background->draw_info.flags = saved;
    Measure(letter_hit);
    trash.Center(center_x + TrashShift, center_y);
}
// 矢印が入るように、手紙のボタン（絵と当たり。手紙の一覧は含まない）を寄せる。OFF にしたら戻す。
void ShiftLetter(void *letter, bool on) {
    if (!on && !letter_shifted) return;
    if (auto *pane = CALL(SsysMaLayoutNode_FindPane)(&At<SsysMaLayoutNode>(letter, LetterLayout), "N_btn"))
        if (const float x = on ? LetterShift : 0.0f; pane->translate[0] != x) lyt::SetPosition(pane, x, pane->translate[1]);
    letter_shifted = on;
}
// 手紙へ切り替えた: ゴミ箱を退かせてから、手紙のボタンを戻す。
void StepLetter(Screen *screen, void *letter, NwLytPane *letter_hit) {
    if (!linked) {
        if (++idle_frames >= RetireFrames && trash.Touched()) Free();
        return;
    }
    if (trash.Current() == HhdTrash::Motion::Out && trash.Done()) {
        Unlink();
        idle_frames = 0;
        return;
    }
    Follow(screen, letter, letter_hit);
    if (trash.Current() != HhdTrash::Motion::Out && (trash.Current() != HhdTrash::Motion::Ok || trash.Done())) trash.Play(HhdTrash::Motion::Out);
    hover = false;
    trash.Step();
    trash.Draw();
}
void DrawArrows(bool shown) { arrows.Step(shown, center_x + ArrowShift, center_y, press.Pressed(), ArrowDistance, Priority); }

// ---- フック ----
__attribute__((noinline)) int WaitInput(Screen *screen) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    if (ground_drop && screen == ActivePocketScreen() && !pocket_select::Owns(screen)) {
        auto *control = &screen->drag_icon_control;
        auto *ends = reinterpret_cast<AcnlDragEndpointsF008 *>(control);
        if (CALL(ButtonActionControl_IsDecided)(control) && control->source && control->target && !IsOwn(control->target) &&
            CALL(DragIconControl_GetTargetIndex)(ends) == GroundTarget &&
            ground_drop(screen, static_cast<unsigned>(CALL(DragIconControl_GetSourceIndex)(ends)))) return 0;
    }
    if (linked && screen == linked && screen == ActivePocketScreen()) {
        auto *control = &screen->drag_icon_control;
        const bool decided = CALL(ButtonActionControl_IsDecided)(control);
        const bool from = IsOwn(control->source), to = IsOwn(control->target);
        if (decided && !enabled && (from || to)) return FinishDrag(control);
        if (decided && to) {
            const unsigned slot = static_cast<unsigned>(
                CALL(DragIconControl_GetSourceIndex)(reinterpret_cast<AcnlDragEndpointsF008 *>(control)));
            auto *player = CurrentPlayer();
            if (slot < 16 && player) {
                EmptyPocket(screen, *player, slot);
                trash.Play(HhdTrash::Motion::Ok);
                hover = false;
                // 品が無くなるとゲームの片付けの音は鳴らないので、ここで鳴らす。
                sound::Play(SoundThrow);
            }
            // 手紙など持ち物の枠以外は捨てず、掴みだけ解いて元へ戻す。
            return FinishDrag(control);
        }
        if (decided && from && !control->target) {
            FinishDrag(control);
            if (pocket_select::Now() != pocket_select::Mode::Off) return 0; // ドロップアイテムを選んでいる間は使わない
            if (!choosing && confirm.Open(center_x, center_y, Rows, 2)) {
                choosing = true;
                choice_player = CurrentPlayer();
            }
            return 0;
        }
    }
    if (pocket_select::Owns(screen)) return pocket_select::Wait(screen);
    return hook.OriginalFunction<int>(screen);
}
__attribute__((noinline)) int Update(Screen *screen) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    // 確認を出している間は、持ち物の画面の更新を止める。
    if (choosing && screen == linked && screen == ActivePocketScreen() &&
        !(*reinterpret_cast<const std::uint32_t *>(vc_MENU_FLAGS_addr) & MenuInTransition))
        return 2;
    return hook.OriginalFunction<int>(screen);
}
__attribute__((noinline)) int Dispose(Screen *screen) {
    auto &hook = CTRPluginFramework::HookContext::GetCurrent();
    // 手紙の部品とドラッグの制御が破棄される前に外す。画面は一覧から外れていても、まだ生きている。
    pocket_select::Forget(screen);
    if (linked && screen == linked) Unlink();
    return hook.OriginalFunction<int>(screen);
}
const HookSpec hooks[] = {
    {{PocketTrashWait_addr, PocketTrashWait_len, PocketTrashWait_crc32}, reinterpret_cast<std::uintptr_t>(WaitInput), HookKind::Mitm},
    {{PocketTrashUpdate_addr, PocketTrashUpdate_len, PocketTrashUpdate_crc32}, reinterpret_cast<std::uintptr_t>(Update), HookKind::Mitm},
    {{PocketTrashDispose_addr, PocketTrashDispose_len, PocketTrashDispose_crc32}, reinterpret_cast<std::uintptr_t>(Dispose), HookKind::Mitm},
};
const CodeCheck checks[] = {
    {PocketTrashCall1_addr, PocketTrashCall1_len, PocketTrashCall1_crc32},
    {PocketTrashCall2_addr, PocketTrashCall2_len, PocketTrashCall2_crc32},
    {PocketTrashCall3_addr, PocketTrashCall3_len, PocketTrashCall3_crc32},
    {PocketTrashCall4_addr, PocketTrashCall4_len, PocketTrashCall4_crc32},
    {PocketTrashCall5_addr, PocketTrashCall5_len, PocketTrashCall5_crc32},
    {PocketTrashCall6_addr, PocketTrashCall6_len, PocketTrashCall6_crc32},
    {PocketTrashCall7_addr, PocketTrashCall7_len, PocketTrashCall7_crc32},
    {PocketTrashCall8_addr, PocketTrashCall8_len, PocketTrashCall8_crc32},
    {PocketTrashCall9_addr, PocketTrashCall9_len, PocketTrashCall9_crc32},
    {PocketTrashCall10_addr, PocketTrashCall10_len, PocketTrashCall10_crc32},
    {PocketTrashCall11_addr, PocketTrashCall11_len, PocketTrashCall11_crc32},
};
HookBatch batch(NativeHookBackend(), hooks);

void Throw(Screen *screen, Player &player, std::uint16_t slots) {
    for (unsigned i = 0; i < 16; ++i) if (slots >> i & 1) EmptyPocket(screen, player, i);
    trash.Play(HhdTrash::Motion::Ok);
    sound::Play(SoundThrow);
}
void StepChoice(const Input &in, Screen *screen, bool context) {
    const bool valid = choosing && context && screen == linked && choice_player && CurrentPlayer() == choice_player;
    confirm.Step(valid, in.keys, in.touching, in.x, in.y); // 取消の後の片付けもここで進む
    // 窓が出ないまま取消になったら、読み終わりを待たずに入力を返す。
    if (!choosing || (confirm.Busy() && !confirm.Discarding())) return;
    choosing = false;
    confirm.TakeResult();
    if (!valid) return;
    switch (Acts[confirm.Row()]) {
    case Act::Choose: refused = !pocket_discard::Start(screen); break;
    case Act::All: Throw(screen, *choice_player, 0xFFFF); break;
    case Act::None: break;
    }
}
} // namespace

Result Wire() {
    if (wired) return Result::Ok;
    if (!VerifyNative(checks) || !pocket_select::Wire() || !pocket_discard::Wire()) return Result::Unsupported;
    const auto result = batch.Wire();
    wired = result == Result::Ok;
    return result;
}
void SetGroundDrop(GroundDrop handler) { ground_drop = handler; }
void Enable(bool on) {
    if (on && !enabled) page = Page::Trash; // ON にした時は、ゴミ箱から
    enabled = on && wired;
    build_failed = false;
}
Output Step(const Input &in) {
    Output out;
    if (!wired) return out;
    auto *screen = ActivePocketScreen();
    const bool context = screen && screen->state_calc_fn == BsMenuItem_WaitInput_Calc_addr && !screen->state_calc_adj &&
                         !in.menu_visible;
    StepChoice(in, screen, context);
    pocket_select::Step();
    if (const auto slots = pocket_discard::Step()) waiting_throw = slots;
    out.refused = refused;
    refused = false;
    if (!context || !enabled) waiting_throw = 0; // 捨てる前に画面を移った・OFF にした時は、捨てずに忘れる
    void *letter = screen ? Letter(screen) : nullptr;
    auto *letter_hit = letter ? At<NwLytPane *>(letter, LetterButton + ButtonHitPane) : nullptr;
    const bool built = letter && letter_hit && At<std::uint8_t>(screen, BuildStage) >= BuiltStage;
    if (built) ShiftLetter(letter, enabled && !At<std::uint8_t>(letter, LetterOpen)); // 一覧の間は画面の端に近いので戻す
    const bool valid = enabled && built && screen->state_calc_fn != BsMenuItem_CloseUpdate_addr && !At<std::uint8_t>(letter, LetterOpen);
    out.choosing = choosing;
    if (!valid || (linked && screen != linked)) {
        Unlink();
        press = {};
        DrawArrows(false);
        retry_frames = 0;
        if (++idle_frames >= RetireFrames && trash.Touched()) Free(); // 描くのをやめて数フレーム後に返す
        return out;
    }
    const auto *control = &screen->drag_icon_control;
    if (!linked) Measure(letter_hit);
    // 品を掴んでいる間と、ほかの操作の途中は受け付けない。画面の座標は、中央が 0・上が正。
    const bool usable = context && arrows.Ready() && !choosing && !waiting_throw && !control->source && pocket_select::Now() == pocket_select::Mode::Off;
    if (const int way = press.Step(usable, in.touching, HitArrow(float(in.x - 160) - center_x, float(120 - in.y) - center_y))) {
        page = Turned(page, way);
        sound::Play(way < 0 ? sound::ScrollUp : sound::ScrollDown);
    }
    out.capture = press.Holds();
    if (page == Page::Letter) {
        StepLetter(screen, letter, letter_hit);
        DrawArrows(true);
        return out;
    }
    if (retry_frames) { --retry_frames; DrawArrows(true); return out; }
    if (!BuildParts()) {
        // 入場の時だけヒープが足りないことがある。項目は ON のまま、少し後に組み直す。
        Free();
        retry_frames = RetryFrames;
        out.build_failed = !build_failed;
        build_failed = true;
        DrawArrows(true);
        return out;
    }
    build_failed = false;
    idle_frames = 0;
    if (!Link(screen, letter)) return out;
    if (trash.Current() == HhdTrash::Motion::Out) trash.Play(HhdTrash::Motion::In); // 退く途中で、また切り替えた
    Follow(screen, letter, letter_hit);
    DrawArrows(true);
    // 選んで戻って来た時は、ゴミ箱が出終わってから捨てる。
    if (waiting_throw && !control->source && (trash.Current() != HhdTrash::Motion::In || trash.Done())) {
        if (auto *player = CurrentPlayer()) Throw(screen, *player, waiting_throw);
        waiting_throw = 0;
    }
    const bool over = IsOwn(control->target) || (IsOwn(control->source) && !control->dragging);
    // 捨てるアニメの途中は替えない。
    if ((trash.Current() != HhdTrash::Motion::Ok || trash.Done()) && over != hover) {
        trash.Play(over ? HhdTrash::Motion::On : HhdTrash::Motion::Off);
        if (over) sound::Play(SoundOver);
        hover = over;
    }
    trash.Step();
    trash.Draw();
    return out;
}
void Shutdown() {
    enabled = false;
    choosing = false;
    confirm.Shutdown();
    pocket_select::Shutdown();
    pocket_discard::Shutdown();
    Unlink();
    trash.Detach();
    arrows.Detach();
    batch.Shutdown();
    wired = false;
}
#undef CALL
} // namespace gohan::game::pocket_trash
