#include "game/card_touch.hpp"
#include "game/card_lifecycle.hpp"
#include "core/signal.hpp"

#ifdef __arm__
#include "game/bottom_screen.hpp"
#include "game/clock.hpp"
#include "game/game_sound.hpp"
#include "game/generated/api.hpp"
#include "game/hook_batch.hpp"
#include "game/memory.hpp"
#include "game/player.hpp"
#include "game/switch_watch.hpp"
#include <CTRPluginFramework.hpp>
#include <array>
#include <cstddef>
#endif

namespace gohan::game::card::touch {
GestureOutput Gesture::Step(Field hit, bool held, bool previous, unsigned available) {
    if (!(available & Mask(hit))) hit = Field::None;
    if (!(available & Mask(captured_))) Reset();
    if (deciding_) {
        if (++frame_ >= DecideFrames) {
            const auto done = captured_;
            Reset();
            return {Field::None, done};
        }
        return {captured_, Field::None, true, false, false, frame_};
    }
    if (held) {
        if (!previous) { Reset(); captured_ = hit; }
        const bool inside = captured_ != Field::None && hit == captured_;
        const bool focus = inside && !hot_;
        hot_ = inside;
        return {inside ? captured_ : Field::None, Field::None, false, focus};
    }
    if (previous && captured_ != Field::None && hit == captured_) {
        deciding_ = true;
        frame_ = 0;
        return {captured_, Field::None, true, false, true, 0};
    }
    Reset();
    return {};
}
namespace {
unsigned Curve(unsigned a, unsigned b, unsigned frame) {
    // 色のキーは接線0。1～4フレームの区間を同じ補間で進める。
    if (frame >= 4) return b;
    const float t = float(frame - 1) / 3.0f;
    const float h = t * t * (3.0f - 2.0f * t);
    return unsigned(float(a) + (float(b) - float(a)) * h + 0.5f);
}
constexpr std::uint32_t Rgb(unsigned r, unsigned g, unsigned b) { return r | (g << 8) | (b << 16); }
}
Ink Feedback(bool deciding, unsigned frame) {
    if (!deciding || frame == 0) return {-1.0f, Rgb(255,136,0), Rgb(255,51,0)};
    return {0.0f, Rgb(Curve(175,0,frame),255,Curve(25,35,frame)),
        Rgb(Curve(0,10,frame),Curve(230,80,frame),120)};
}

TabPhase ReadTabPhase(TabCalc calc, unsigned command, unsigned shown, unsigned moving,
                      bool entering, bool leaving) {
    constexpr unsigned buttons = 0x7FF, closeButton = 0x400, animating = 0x8000;
    if (calc == TabCalc::Other) return TabPhase::Invalid;
    if (command == 7 && calc == TabCalc::Select && !entering && !leaving && !(moving & animating))
        return TabPhase::Hiding;
    if (command == 6 && calc == TabCalc::Select && !entering && !leaving && !(moving & animating))
        return TabPhase::Showing;
    if (command != 11) return TabPhase::Invalid;
    if (calc == TabCalc::AllOut && !entering) return TabPhase::Hiding;
    if (calc == TabCalc::TopIn && !leaving) return TabPhase::Showing;
    if (calc != TabCalc::Select || entering || leaving || (moving & animating)) return TabPhase::Invalid;
    if (!(shown & buttons)) return TabPhase::Hidden;
    if (shown & closeButton) return TabPhase::Shown;
    return TabPhase::Invalid;
}
#ifdef __arm__
namespace {
using namespace generated;
#define CALL(name) reinterpret_cast<name##_t>(name##_addr)
using Address = std::uintptr_t;
core::Signal stopping;
constexpr Address PassportActive = 0x0094A00C, PassportPage = 0x0094A010;
constexpr Address MenuRequestedId = 0x00949D1F;
constexpr Address PassportVtable = 0x008E91EC, PopulatePage = 0x0025C244, PassportNeutral = 0x0025BBC0;
constexpr unsigned PassportBytes = 41824, ProfilePanel = 2084, ProfileLayout = 3260;
constexpr unsigned PassportMenu = 3, PassportProfile = 549, ProfilePage = 2, PassportTab = 3;
constexpr unsigned TabBytes = 6582, ManagerBytes = 521, MaxWait = 240;
constexpr Address TabAllOut = 0x006D6A98, TabTopIn = 0x006D61E8, TabConsume = 0x006D3F04;
constexpr unsigned TabHide = 7, TabShow = 6;
constexpr unsigned MenuFieldHidden = MenuFlags_MapOutDone;
constexpr std::uint32_t SoundTouch = 0x01000398;
constexpr const char *TextPanes[] = {"T_vill_00", "T_plyr_00", "T_brth_00", "T_dream_00", "S_dream_00", "T_nmb_00", "S_nmb_00"};

template<class T> T &At(Address address, unsigned offset = 0) { return *reinterpret_cast<T *>(address + offset); }
bool Live(Address address, unsigned size) { return memory::IsHeapPointer(address) && memory::Readable(address, size); }
Address ActiveCard() { return At<Address>(PassportActive); }
std::uint32_t Flags() { return At<std::uint32_t>(vc_MENU_FLAGS_addr); }
bool EmptyMenu() { return CALL(Menu_IsIdleAndEmpty)(); }
bool Keyboard() { return At<Address>(g_BsSkb_addr) != 0; }

struct TabImage { Address manager = 0, tab = 0; };
TabImage ReadOwnedTab() {
    const auto mgr = At<Address>(g_BsMenuMgr_addr);
    if (!Live(mgr, ManagerBytes)) return {};
    const auto tab = At<Address>(mgr, 480);
    if (!Live(tab, TabBytes) || At<Address>(mgr, 484) || At<Address>(mgr, 488) || At<Address>(mgr, 492)) return {};
    if (At<unsigned char>(g_BsMenuMapCommand_addr) != 2 || At<unsigned char>(g_BsMenuSubscreenCommand_addr) != 2 ||
        At<Address>(tab, 36) || At<unsigned char>(tab, 6427) != PassportTab || !(Flags() & MenuFieldHidden)) return {};
    return {mgr, tab};
}
TabPhase PhaseOf(TabImage tab) {
    if (!tab.tab) return TabPhase::Invalid;
    const auto calc = At<Address>(tab.tab, 32);
    const auto kind = calc == BsMenuTab_TabSelectUpdate_addr ? TabCalc::Select :
        calc == TabAllOut ? TabCalc::AllOut : calc == TabTopIn ? TabCalc::TopIn : TabCalc::Other;
    return ReadTabPhase(kind, At<unsigned char>(g_BsMenuTabCommand_addr), At<std::uint16_t>(tab.tab, 6578),
        At<std::uint16_t>(tab.tab, 6580), At<unsigned char>(tab.tab, 6419), At<unsigned char>(tab.tab, 6420));
}
TabImage NativeTab() {
    const auto tab = ReadOwnedTab();
    return PhaseOf(tab) == TabPhase::Shown ? tab : TabImage{};
}
Address NativeOwner(unsigned &room) {
    if (!clock::Offline()) return 0;
    switch_watch::Sample s;
    if (!switch_watch::Read(s) || s[switch_watch::NextRoom] != 0xA5 || s[switch_watch::Requested] != 0xFFFF ||
        !s[switch_watch::Scene] || !s[switch_watch::Actor]) return 0;
    room = s[switch_watch::Room];
    const auto save = reinterpret_cast<Address>(player::LocalSave());
    if (!save || reinterpret_cast<Address>(CALL(Save_GetCurrentPlayer)()) != save) return 0;
    const auto slot = CALL(vc_PLAYER_2_PPOFFSET)(4);
    const auto garden = At<Address>(g_GardenSaveBasePtr_addr);
    if (slot >= 4 || !Live(garden, 1)) return 0;
    const auto resident = garden + offsetof(AcnlGardenSavePrefix, players) + slot * sizeof(AcnlPlayerSave);
    return resident == save ? save : 0;
}
bool CardType(Address p) {
    return Live(p, PassportBytes) && At<Address>(p) == PassportVtable && At<std::uint16_t>(p, 12) == PassportProfile &&
        At<unsigned char>(p, 36) == PassportMenu && !At<unsigned char>(p, 15);
}
bool OwnList(Address card) {
    auto *head = At<g_MenuScreenListHead_t>(g_MenuScreenListHead_addr);
    return Live(reinterpret_cast<Address>(head), sizeof(*head)) && !head->next &&
        reinterpret_cast<Address>(head->actor) == card;
}
bool ControlBusy(Address control) {
    return (At<std::uint32_t>(control, 212) & 1u) ||
        (At<Address>(control, 184) == ButtonActionControl_StateDecideAnim_addr && !At<Address>(control, 188));
}
struct CardImage { Identity id; TabImage tab; unsigned room = 0; };
CardImage NativeCard() {
    const auto p = ActiveCard();
    if (!CardType(p) || !OwnList(p) || At<std::uint32_t>(PassportPage) != ProfilePage ||
        At<Address>(p, 41804) != p + ProfilePanel || At<Address>(p, 52) != PassportNeutral || At<Address>(p, 56) ||
        At<unsigned char>(p + ProfilePanel, 4) || At<unsigned char>(p + ProfilePanel, 5) ||
        At<unsigned char>(g_MenuOpenState_addr) != 1 || Keyboard() ||
        !(Flags() & MenuFlags_EnterDone) || (Flags() & MenuFlags_CloseRequested) ||
        ControlBusy(p + 1180) || ControlBusy(p + 6420) || ControlBusy(p + 7180)) return {};
    const auto tab = NativeTab();
    if (!tab.tab || At<unsigned char>(tab.manager, 510) || At<unsigned char>(tab.manager, 520) ||
        (Flags() & 0x800u) || ControlBusy(tab.tab + 1172) || ControlBusy(tab.tab + 1560)) return {};
    unsigned room = 0;
    const auto owner = NativeOwner(room);
    if (!owner) return {};
    // ページ2の作成が Save_GetCurrentPlayer の内容だけで行われる本人クラス。
    return {{p, owner, owner, true, true, true}, tab, room};
}

// 選択した文字だけを変え、元の位置・色を同じパネルに返す。陰の文字は色ではなく位置だけ同期する。
struct RawStamp {
    Address garden = 0, scene = 0, actor = 0;
    Address net = 0;
    unsigned room = 0, onlineSlot = 0;
    bool operator==(const RawStamp &) const = default;
    bool Valid() const { return garden && scene && actor && net; }
};
RawStamp Stamp() {
    switch_watch::Sample v;
    if (!switch_watch::Read(v) || v[switch_watch::NextRoom] != 0xA5 || v[switch_watch::Requested] != 0xFFFF ||
        !memory::Readable(g_GardenSaveBasePtr_addr, sizeof(Address))) return {};
    if (!memory::Readable(g_NetGameMgrPtr_addr, sizeof(Address))) return {};
    const auto net = At<Address>(g_NetGameMgrPtr_addr);
    // clock::Offline と同じ保存済みの通信フラグ・参加枠を読むだけ。停止中にはゲーム関数を使わない。
    constexpr unsigned OwnSlot = 78440, Peers = 78444, NetFlag = 0x132AD;
    if (!Live(net, NetFlag + 1) || At<unsigned char>(net, NetFlag)) return {};
    const unsigned own = At<unsigned char>(net, OwnSlot), peers = At<unsigned char>(net, Peers) & 0x0F;
    if (peers && (own >= 4 || (peers & ~(1u << own)))) return {};
    return {At<Address>(g_GardenSaveBasePtr_addr), v[switch_watch::Scene], v[switch_watch::Actor], net, v[switch_watch::Room], own};
}
struct TextImage {
    NwLytTextBox *box = nullptr;
    float y = 0;
    std::uint32_t top = 0, bottom = 0;
    bool color = false;
    float paintedY = 0;
    std::uint32_t paintedTop = 0, paintedBottom = 0;
    bool painted = false;
};
struct Visual {
    Address card = 0;
    Field field = Field::None;
    NwLytPane *root = nullptr;
    RawStamp stamp;
    std::array<TextImage, 7> texts{};
};
Visual visual;
SsysMaLayoutNode *Layout(Address card, bool active = true) {
    if (!CardType(card) || (active && At<Address>(card, 41804) != card + ProfilePanel)) return nullptr;
    auto *layout = reinterpret_cast<SsysMaLayoutNode *>(card + ProfileLayout);
    return Live(reinterpret_cast<Address>(layout->root), sizeof(NwLytPane)) ? layout : nullptr;
}
NwLytTextBox *FindText(SsysMaLayoutNode *layout, unsigned i) {
    auto *box = CALL(SsysMaLayoutNode_FindTextBox)(layout, TextPanes[i]);
    return Live(reinterpret_cast<Address>(box), sizeof(*box)) ? box : nullptr;
}
void ClearVisual() {
    if (!visual.card) return;
    if (visual.stamp.Valid() && visual.stamp == Stamp() && ActiveCard() == visual.card)
    if (auto *layout = Layout(visual.card, false); layout && layout->root == visual.root) {
        for (unsigned i = 0; i < visual.texts.size(); ++i) {
            const auto &s = visual.texts[i];
            if (s.box && FindText(layout, i) == s.box) {
                s.box->pane.translate[1] = s.y;
                if (s.color) { s.box->top_color = s.top; s.box->bottom_color = s.bottom; s.box->dirty |= 1u; }
            }
        }
        CALL(vc_ACSYSTEM_DATA2)(layout);
    }
    visual = {};
}
void Paint(Address card, const GestureOutput &out) {
    if (!card || out.paint == Field::None) { ClearVisual(); return; }
    if (visual.card != card || visual.field != out.paint) {
        ClearVisual();
        auto *layout = Layout(card);
        if (!layout) return;
        visual.card = card; visual.field = out.paint; visual.root = layout->root; visual.stamp = Stamp();
        for (unsigned i = 0; i < visual.texts.size(); ++i) {
            if (TextField(TextPanes[i]) != out.paint) continue;
            auto *box = FindText(layout, i);
            if (box) visual.texts[i] = {box, box->pane.translate[1], box->top_color, box->bottom_color, TextPanes[i][0] == 'T'};
        }
    }
    auto *layout = Layout(card);
    if (!layout) { visual = {}; return; }
    const auto ink = Feedback(out.deciding, out.frame);
    for (unsigned i = 0; i < visual.texts.size(); ++i) {
        auto &s = visual.texts[i];
        if (!s.box || FindText(layout, i) != s.box) continue;
        s.box->pane.translate[1] = s.y + ink.y;
        if (s.color) {
            s.box->top_color = (s.top & 0xFF000000u) | ink.top;
            s.box->bottom_color = (s.bottom & 0xFF000000u) | ink.bottom;
            s.box->dirty |= 1u;
        }
        s.paintedY = s.box->pane.translate[1]; s.paintedTop = s.box->top_color;
        s.paintedBottom = s.box->bottom_color; s.painted = true;
    }
    CALL(vc_ACSYSTEM_DATA2)(layout);
}

enum class Stage { Idle, Selected, Closing, Input, Returning };
Stage stage = Stage::Idle;
CardImage saved;
RawStamp savedStamp;
Gesture gesture;
unsigned available = 0, wait = 0;
bool ready = false, failed = false, hideIssued = false, showIssued = false, draining = false;
Address created = 0, sampledCard = 0, sampledOwner = 0;
void Reset() {
    ClearVisual(); gesture.Reset(); stage = Stage::Idle; saved = {}; savedStamp = {}; wait = 0;
    failed = hideIssued = showIssued = draining = false; created = sampledCard = sampledOwner = 0;
}
bool SameTab() {
    const auto tab = ReadOwnedTab();
    unsigned room = 0;
    if (!saved.id.localPlayer || !tab.tab || tab.tab != saved.tab.tab || tab.manager != saved.tab.manager ||
        !savedStamp.Valid() || !(savedStamp == Stamp()) || NativeOwner(room) != saved.id.localPlayer || room != saved.room)
        return false;
    return OwnsTabPhase(PhaseOf(tab), hideIssued, showIssued);
}
bool EmptyForCard() {
    return !ActiveCard() && EmptyMenu() && !Keyboard() && !At<unsigned char>(saved.tab.manager, 510) &&
        !(Flags() & (MenuFlags_EnterStarted | MenuFlags_EnterDone | MenuFlags_CloseRequested));
}
bool RestoreTabs() {
    const auto phase = PhaseOf(saved.tab);
    if (phase == TabPhase::Shown) return true;
    if (phase == TabPhase::Hidden && !showIssued && created && ActiveCard() == created && CardType(created) && OwnList(created)) {
        // 純正コメントは本人カードのページ生成に成功してから上のタブを出す。
        At<unsigned char>(g_BsMenuTabCommand_addr) = TabShow;
        showIssued = true;
    }
    return false;
}
bool RequestReturn() {
    const auto phase = PhaseOf(saved.tab);
    if ((phase != TabPhase::Hidden && phase != TabPhase::Shown) || !EmptyForCard()) return false;
    if (!reinterpret_cast<Menu_RequestOpen_t>(Menu_RequestOpen_addr)(PassportMenu, 1)) return false;
    stage = Stage::Returning; wait = 0; return true;
}
bool ProfileReturned() {
    if (!RestoreTabs()) return false;
    const auto now = NativeCard();
    return now.id.Own() && now.id.localPlayer == saved.id.localPlayer && now.id.passport == created;
}
void Drain() {
    if (!SameTab()) { Reset(); return; }
    if (stage == Stage::Returning) {
        if (ProfileReturned()) { Reset(); return; }
    } else if (NativeCard().id.Own()) {
        // 閉じる命令がまだ消費されていない時はNativeCardが成立しない。
        Reset(); return;
    } else if (!stopping.Get() && RequestReturn()) {
        return;
    }
    if (stopping.Get() || ++wait > MaxWait) {
        // 終了・復帰失敗時は、同じ所有タブの空画面だけ純正メニュー退場を残す。
        // 入退場中/子が残る間は他の入力を破壊しない。
        const auto phase = PhaseOf(saved.tab);
        if (EmptyForCard() && (phase == TabPhase::Shown || phase == TabPhase::Hidden)) {
            CloseBottomMenu(); Reset(); return;
        }
        if (!stopping.Get()) Reset();
    }
}

// 生成時だけプロフィールを同じページから開く。ゲームの通常の登録・タブ切替は変えない。
__attribute__((noinline)) int OnPopulate(Address object) {
    CallbackScope scope;
    auto &context = CTRPluginFramework::HookContext::GetCurrent();
    const bool own = ready && !stopping.Get() && stage == Stage::Returning && !created && !ActiveCard() && CardType(object) && SameTab() &&
        At<unsigned char>(MenuRequestedId) == PassportMenu && OwnList(object) &&
        (At<unsigned char>(g_MenuOpenState_addr) == 1 || At<unsigned char>(g_MenuOpenState_addr) == 3);
    if (own) At<std::uint32_t>(PassportPage) = ProfilePage;
    const int result = context.OriginalFunction<int>(object);
    if (own && result) created = object;
    return result;
}
const HookSpec hooks[] = {{{PopulatePage, 16, 0x2DF7BB89u}, reinterpret_cast<Address>(OnPopulate), HookKind::Mitm}};
HookBatch batch(NativeHookBackend(), hooks);
constexpr CodeCheck checks[] = {
    {PassportNeutral,16,0xB94C8963u}, {0x0025CCD8,16,0xE4577024u}, {0x0025CEB4,16,0xE1EC8D69u},
    {Menu_RequestOpen_addr,16,0x8D60E1D9u}, {Menu_IsIdleAndEmpty_addr,16,0x318D59B4u},
    {Layout_TransformTouchPixelsToLocal_addr,16,0x4F003918u}, {0x004BE2A4,16,0x101C6A66u},
    {SsysMaLayoutNode_FindTextBox_addr,16,0x6CF885AFu}, {Save_GetCurrentPlayer_addr,16,0x18D2DFA5u},
    {vc_PLAYER_2_PPOFFSET_addr,16,0x58DEC2FDu}, {Save_GetPlayerByOnlineSlot_addr,16,0x5CFF65D6u},
    {Game_PlaySound_addr,16,0x37E262A3u}, {BsHandCursor_Hide_addr,16,0x95A3C9FFu},
    {BsMenuTab_TabSelectUpdate_addr,16,0x94CA1479u}, {vc_ACSYSTEM_DATA2_addr,16,0x1212F378u},
    {TabAllOut,16,0x67DC609Eu}, {TabTopIn,16,0xD0577AB0u}, {TabConsume,16,0x8C635390u}
};
#undef CALL
}
bool Wire() {
    if (ready) return true;
    stopping.Set(false);
    ready = VerifyNative(checks) && batch.Wire() == Result::Ok;
    return ready;
}
void RequestShutdown() { stopping.Set(); }
void Shutdown() {
    RequestShutdown();
    if (!ready) return;
    // 停止中にゲームのUI関数を呼ばない。同じ生存カード・木・最終描画値が一致する文字だけ返す。
    if (visual.card && visual.stamp.Valid() && visual.stamp == Stamp() && ActiveCard() == visual.card && OwnList(visual.card)) {
        if (auto *layout = Layout(visual.card, false); layout && layout->root == visual.root) {
            for (const auto &s : visual.texts) {
                if (!s.painted || !s.box || !Live(reinterpret_cast<Address>(s.box), sizeof(*s.box))) continue;
                auto *p = &s.box->pane;
                bool belongs = false;
                for (unsigned n = 0; p && n < 32; ++n) {
                    if (!Live(reinterpret_cast<Address>(p), sizeof(*p))) break;
                    if (p == visual.root) { belongs = true; break; }
                    p = p->parent;
                }
                if (!belongs || s.box->pane.translate[1] != s.paintedY ||
                    (s.color && (s.box->top_color != s.paintedTop || s.box->bottom_color != s.paintedBottom))) continue;
                const auto address = reinterpret_cast<Address>(s.box);
                MemInfo mem; PageInfo page;
                if (R_FAILED(svcQueryMemory(&mem, &page, address)) || !(mem.perm & MEMPERM_WRITE) ||
                    address < mem.base_addr || address - mem.base_addr > mem.size || sizeof(*s.box) > mem.size - (address - mem.base_addr)) continue;
                s.box->pane.translate[1] = s.y;
                if (s.color) { s.box->top_color = s.top; s.box->bottom_color = s.bottom; s.box->dirty |= 1u; }
            }
        }
    }
    // 既に空になった自分のタブだけ、通常のメニューアウト命令を残してゲームに後始末を委ねる。
    // 他の画面が開いたままなら無理に閉じない。発行済みの純正退場/復帰要求もゲームが扱う。
    if (stage != Stage::Idle && stage != Stage::Selected && savedStamp.Valid() && savedStamp == Stamp()) {
        const auto tab = ReadOwnedTab();
        const auto phase = PhaseOf(tab);
        const bool pendingHide = tab.tab && phase == TabPhase::Hiding && hideIssued &&
            At<Address>(tab.tab, 32) == BsMenuTab_TabSelectUpdate_addr && At<unsigned char>(g_BsMenuTabCommand_addr) == TabHide;
        if (tab.tab && tab.tab == saved.tab.tab && tab.manager == saved.tab.manager &&
            (phase == TabPhase::Hidden || phase == TabPhase::Shown || pendingHide) && !Keyboard() &&
            At<unsigned char>(g_MenuOpenState_addr) == 1 && !At<unsigned char>(tab.manager, 510)) {
            if (!ActiveCard() && !At<Address>(g_MenuScreenListHead_addr) &&
                !(Flags() & (MenuFlags_EnterStarted | MenuFlags_EnterDone | MenuFlags_CloseRequested)))
                At<unsigned char>(g_BsMenuTabCommand_addr) = 3;
            else if (phase == TabPhase::Hidden && created && ActiveCard() == created && CardType(created) && OwnList(created))
                At<unsigned char>(g_BsMenuTabCommand_addr) = TabShow;
        }
    }
    ready = false; batch.ShutdownStopped(); available = 0; gesture.Reset(); stage = Stage::Idle;
    saved = {}; savedStamp = {}; visual = {}; wait = 0;
    failed = hideIssued = showIssued = draining = false; created = sampledCard = sampledOwner = 0;
}
void SetAvailable(unsigned mask) { available = mask; }
Field TakeSelection(Address &localPlayer) {
    localPlayer = 0;
    if (!ready || stopping.Get()) return Field::None;
    if (draining) { Drain(); return Field::None; }
    if (stage != Stage::Idle) return Field::None;
    if (!EditingEnabled()) { ClearVisual(); gesture.Reset(); return Field::None; }
    const auto now = NativeCard();
    if (!now.id.Own()) { Reset(); return Field::None; }
    if (sampledCard != now.id.passport || sampledOwner != now.id.localPlayer) {
        ClearVisual(); gesture.Reset();
        sampledCard = now.id.passport; sampledOwner = now.id.localPlayer;
    }
    const auto &input = At<AcnlTouchState>(g_TouchState_addr);
    const auto hit = ReadNativeTextHit(now.id, unsigned(input.position_x), unsigned(input.position_y));
    const auto out = gesture.Step(hit, input.held != 0, input.previous_held != 0, available);
    Paint(now.id.passport, out);
    if (out.focus) {
        const auto mgr = now.tab.manager;
        const auto cursor = At<Address>(mgr, 500);
        if (At<unsigned char>(mgr, 64) == 1 && Live(cursor, 1235))
            reinterpret_cast<BsHandCursor_Hide_t>(BsHandCursor_Hide_addr)(reinterpret_cast<void *>(cursor));
        sound::Play(SoundTouch);
    }
    if (out.sound) sound::Play(sound::Decide);
    if (out.decided == Field::None) return Field::None;
    saved = now; savedStamp = Stamp(); stage = Stage::Selected; localPlayer = now.id.localPlayer;
    return out.decided;
}
bool BeginClose() {
    if (stopping.Get() || !EditingEnabled() || stage != Stage::Selected || !Healthy()) return false;
    const auto now = NativeCard();
    if (!now.id.Own() || now.id.passport != saved.id.passport || now.id.localPlayer != saved.id.localPlayer) return false;
    // 純正メニュー退場と同じく、所有しているタブの手カーソルだけ解除する。
    if (At<unsigned char>(now.tab.manager, 64) == 1) {
        const auto cursor = At<Address>(now.tab.manager, 500);
        if (Live(cursor, 1235)) reinterpret_cast<BsHandCursor_Hide_t>(BsHandCursor_Hide_addr)(reinterpret_cast<void *>(cursor));
        At<unsigned char>(now.tab.manager, 64) = 0;
    }
    RequestBottomScreenClose(); stage = Stage::Closing; wait = 0;
    return true;
}
bool Busy() { return stage != Stage::Idle; }
bool Healthy() {
    if (!ready || failed) return false;
    if (stage == Stage::Idle) return true;
    if (draining || !SameTab()) { failed = true; return false; }
    return true;
}
bool Closed() {
    if (stage == Stage::Input) return Healthy();
    if (stage != Stage::Closing || !Healthy()) return false;
    if (++wait > MaxWait) { failed = true; return false; }
    if (!EmptyForCard()) return false;
    if (!hideIssued && PhaseOf(saved.tab) == TabPhase::Shown) {
        // 純正コメントの親画面が退場した時と同じ全タブ退場命令。
        At<unsigned char>(g_BsMenuTabCommand_addr) = TabHide;
        hideIssued = true;
    }
    if (PhaseOf(saved.tab) != TabPhase::Hidden) return false;
    stage = Stage::Input; wait = 0; return true;
}
bool BeginReturn() {
    if (stopping.Get()) return false;
    if (stage == Stage::Returning) return Healthy();
    if (stage != Stage::Input || !Healthy()) return false;
    if (++wait > MaxWait) { failed = true; return false; }
    return RequestReturn();
}
bool Returned() {
    if (stage != Stage::Returning || !Healthy()) return false;
    if (++wait > MaxWait) { failed = true; return false; }
    if (!ProfileReturned()) return false;
    Reset(); return true;
}
void Abort() {
    ClearVisual(); gesture.Reset();
    if (stage == Stage::Idle || stage == Stage::Selected) { Reset(); return; }
    if (!draining) { draining = true; wait = 0; }
    Drain();
}
#else
bool Wire() { return false; }
void RequestShutdown() {}
void Shutdown() {}
void SetAvailable(unsigned) {}
Field TakeSelection(std::uintptr_t &owner) { owner = 0; return Field::None; }
bool BeginClose() { return false; }
bool Busy() { return false; }
bool Healthy() { return false; }
bool Closed() { return false; }
bool BeginReturn() { return false; }
bool Returned() { return false; }
void Abort() {}
#endif
} // namespace gohan::game::card::touch
