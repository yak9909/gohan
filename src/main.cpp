#include "core/jobs.hpp"
#include "game/item_names.hpp"
#include "features/pocket_items/pocket_items.hpp"
#include "features/hidden_items/hidden_items.hpp"
#include "features/inventory_options/inventory_options.hpp"
#include "features/pocket_trash/pocket_trash.hpp"
#include "features/chat/chat_commands.hpp"
#include "features/passport/passport.hpp"
#include "features/drop_item/drop_item.hpp"
#include "features/feet_name/feet_name.hpp"
#include "features/player_call/player_call.hpp"
#include "features/badge/badge.hpp"
#include "core/trace.hpp"
#include "game/crash_screen.hpp"
#include "menu/engine.hpp"
#include "menu_ids.hpp"
#include "features/item_pick/item_pick.hpp"
#include "features/kanji/kanji.hpp"
#include "core/feature.hpp"
#include "features/menu_screen/menu_screen.hpp"
#include "features/status/status.hpp"
#include "features/player/player.hpp"
#include "features/field/field.hpp"
#include "features/town/town.hpp"
#include "features/town/fruit.hpp"
#include "features/unlock_works/unlock_works.hpp"
#include "features/town/grass_type.hpp"
#include "features/town_street/town_street.hpp"
#include "features/map_collapse/map_collapse.hpp"
#include "features/map_players/map_players.hpp"
#include "features/radial/radial.hpp"
#include "features/public_works/public_works.hpp"
#include "features/map_editor/map_editor.hpp"
#include "features/gameplay/gameplay.hpp"
#include "features/resources/resources.hpp"
#include "features/hhd_style/hhd_style.hpp"
#include "features/room_camera/room_camera.hpp"
#include "features/room_decorate/room_decorate.hpp"
#include "features/room_interior/room_interior.hpp"
#include "game/frame_hook.hpp"
#include "game/kanji_service.hpp"
#include "game/memory.hpp"
#include "features/movement/movement.hpp"
#include "features/actions/actions.hpp"
#include "features/ground_place/ground_place.hpp"
#include "features/drop_method/drop_method.hpp"
#include "features/field_touch/field_touch.hpp"
#include "features/backup/backup.hpp"
#include "features/player_switch/player_switch.hpp"
#include "features/pretendo/pretendo.hpp"
#include "features/island_sessions/island_sessions.hpp"
#include "features/best_friend/best_friend.hpp"
#include "features/island_overlay/island_overlay.hpp"
#include "features/reactions_unlocks/reactions_unlocks.hpp"
#include "game/island_village_list.hpp"
#include "features/shizue_skip/shizue_skip.hpp"
#include "features/day_change/day_change.hpp"
#include "game/input_hook.hpp"
#include "game/lyt/top_overlay.hpp"
#include "ui/renderer/renderer.hpp"
#include "ui/native_panels.hpp"
#include "ui/lease/bottom_screen_lease.hpp"
#include "world/fgobj_draw_hook.hpp"
#include "world/unit_cursor.hpp"
#include "world/preview.hpp"
#include "world/map_clones.hpp"
#include "features/item_model/item_model.hpp"
#include "features/memory_dev/memory_dev.hpp"
#include "features/motion_dev/motion_dev.hpp"
#include "features/world_dev/world_dev.hpp"
#include "features/switch_dev/switch_dev.hpp"
#include "features/grass/grass.hpp"
#include "features/terrain/terrain.hpp"
#include "features/view_dev/view_dev.hpp"
#include "features/hhd_style/clone_tuning.hpp"
#include "world/model_viewer.hpp"
#include <CTRPluginFramework.hpp>
#include <new>

namespace {
gohan::core::FeatureRegistry features;

#ifdef GOHAN_DEV
void ToggleRenderer(CTRPluginFramework::MenuEntry *) {
    namespace renderer = gohan::ui::renderer;
    static bool requested = false;
    // 器は初めて使う時にプラグインのヒープに取り、以後は持ち続ける（静的な容量に含めない）。
    static renderer::BottomCanvas *canvas = nullptr;
    if (!canvas) canvas = new (std::nothrow) renderer::BottomCanvas;
    if (!canvas) return;
    // 下画面だけを使う（上画面は gohan のメニューが使う）。切るときは空の下画面を確定する。
    canvas->Begin(renderer::Screen::Bottom);
    if (!requested) {
        canvas->FrameRect({20, 20, 120, 40}, 0xFFFFFFFFu);
        canvas->Text(32, 32, "gohan", 0xFFFFFFFFu, 2);
    }
    if (renderer::Commit(*canvas, renderer::Screen::Bottom) && renderer::SetEnabled(!requested))
        requested = !requested;
}

void ToggleGohanMenu(CTRPluginFramework::MenuEntry *) {
    // 次のフレームで開閉する。競合した時は、もう一度押す。
    gohan::features::menu_screen::RequestToggle();
}
void ToggleInput(CTRPluginFramework::MenuEntry *) { gohan::game::ToggleInputHooks(); }
#endif

// 止まった時の記録に、ON の項目と、開発版では直前の動きを足す。
void WriteCrashDetails(gohan::core::TextWriter &out) {
    for (gohan::menu::u16 i = 0; i < gohan::menu::kMenuItemCount; ++i) {
        bool fixed = false;
        if (!gohan::menu::ItemOn(i, fixed)) continue;
        out.Append("on ").Append(gohan::menu::kMenuItems[i].key).Append(fixed ? " fixed\n" : "\n");
    }
    // 選ぶ・数値の設定は、初めの値から変えた物を残す。
    for (gohan::menu::u16 i = 0; i < gohan::menu::kMenuItemCount; ++i) {
        const auto &item = gohan::menu::kMenuItems[i];
        gohan::menu::s32 value;
        if (!gohan::menu::ReadSetting(i, value) || value == item.def) continue;
        out.Append("set ").Append(item.key).Append(" ").Unsigned(static_cast<std::uint32_t>(value), 16, 1);
        if (item.control == gohan::menu::Control::Select && value >= 0 && value < item.option_count) out.Append(" ").Append(item.options[value]);
        out.Append("\n");
    }
#ifdef GOHAN_DEV
    for (std::size_t i = 0; i < gohan::core::trace::Count(); ++i) {
        const auto e = gohan::core::trace::At(i);
        out.Append("trace ").Unsigned(e.frame).Append(" ").Append(e.tag ? e.tag : "?").Append(" ").Unsigned(e.a, 16, 8).Append(" ").Unsigned(e.b, 16, 8).Append("\n");
    }
#endif
    out.Append("end\n");
}

bool OpenCtrpfMenu() {
    const bool allow = gohan::features::menu_screen::ShouldOpenCtrpfMenu();
    if (allow) gohan::game::InputCtrpfOpening();
    return allow;
}

// CTRPF の終了の合図（PLG_ABOUT_TO_EXIT）のスレッドで動く。CTRPF が作業の管理と fs を閉じる前に保存の作業を終え、ソパカはフレームを待たない専用停止経路を通す。
// features.ShutdownAll は呼ばない: ゲームのフックの Shutdown は Process::Pause（上限の無い WaitFramePaused）を通り、
// 終了の途中でコマが止まっていると合図の返答まで届かなくなるおそれがある。ShutdownAll は menu.Run() の後だけ。
// ほかの合図（スリープ・HOME・入れ替え）では何もしない。
void OnProcessEvent(CTRPluginFramework::Process::Event event) {
    if (event == CTRPluginFramework::Process::Event::EXIT) {
        gohan::features::menu_screen::RequestStopSaving(); // 下の停止で外れた効果を、次の起動の OFF として残さない。
        gohan::features::backup::StopForExit(); // SD の長い作業を先にやめさせる。作業の管理を止める時に待たせない
        gohan::features::reactions_unlocks::StopForExit();
        gohan::features::best_friend::StopForExit();
        gohan::features::island_overlay::StopForExit();
        gohan::features::island_sessions::StopForExit(); // 終了時は新規検索と一覧の開始を止める。
        gohan::features::passport::StopForExit(); // フレーム同期を待たないソパカ専用の停止。
        gohan::features::menu_screen::StopSavingForExit();
        gohan::core::jobs::StopForExit();
        gohan::features::backup::ReleaseForExit();
        gohan::game::kanji::StopForExit();
    }
}
} // namespace

namespace CTRPluginFramework {
int main() {
    gohan::game::crash_screen::Install(WriteCrashDetails); // ほかの物より先に
    Process::SetProcessEventCallback(OnProcessEvent);
    PluginMenu menu("gohan", 3, 0, 0, "日本版の無印＋更新に対応。作り直し中です。");
    menu.SynchronizeWithFrame(true);
    // 起動時の CTRPF の「Plugin ready!」は出さない（公開の API。同梱の CTRPF は変えない）。
    menu.ShowWelcomeMessage(false);
    menu += new MenuEntry("gohan（作り直し中）", nullptr, gohan::features::status::Show,
                          "版と骨格の状態を表示します。");
    // 終了は同じ段で登録と逆の順。描画の部品は、毎フレームのフックを止める前に資源を排出する。
    features.Add(gohan::core::jobs::JobsFeature());
    features.Add(gohan::game::FrameHookFeature());
    features.Add(gohan::game::InputPadFeature());
    features.Add(gohan::game::InputControllerFeature());
    features.Add(gohan::game::memory::Feature());
    features.Add(gohan::game::lyt::TopOverlayFeature());
    features.Add(gohan::ui::renderer::RendererFeature());
    // 強制終了でも、純正の駅の一覧が退場するまで下画面の資源を返した扱いにしない。
    if (!gohan::ui::bottom_screen_lease::ConfigureCleanup(11, +[] {
        gohan::game::island_village_list::Step();
        return !gohan::game::island_village_list::Busy();
    })) return 1;
    features.Add(gohan::ui::native_panels::Feature());
    features.Add(gohan::features::map_collapse::Feature());
    features.Add(gohan::features::map_players::Feature());
    features.Add(gohan::world::FgobjDrawHook::Feature());
    features.Add(gohan::world::UnitCursor::Feature());
    features.Add(gohan::world::Preview::Feature());
    features.Add(gohan::world::MapClones::Feature());
    features.Add(gohan::game::items::NamesFeature());
    features.Add(gohan::features::pocket_items::Feature());
    features.Add(gohan::features::hidden_items::Feature());
    features.Add(gohan::features::inventory_options::Feature());
    features.Add(gohan::features::pocket_trash::Feature());
    features.Add(gohan::features::hhd_style::Feature());
    features.Add(gohan::features::room_camera::Feature());
    features.Add(gohan::features::room_decorate::Feature());
    features.Add(gohan::features::room_interior::Feature());
    features.Add(gohan::features::chat::Feature());
    features.Add(gohan::features::passport::Feature());
    features.Add(gohan::features::kanji::Feature());
    features.Add(gohan::features::drop_item::Feature());
    features.Add(gohan::features::feet_name::Feature());
    features.Add(gohan::features::player_call::Feature());
    features.Add(gohan::features::badge::Feature());
    features.Add(gohan::features::player::Feature());
    features.Add(gohan::features::field::Feature());
    features.Add(gohan::features::town::Feature());
    features.Add(gohan::features::town::fruit::Feature());
    features.Add(gohan::features::unlock_works::Feature());
    features.Add(gohan::features::town::grass_type::Feature());
    features.Add(gohan::features::town_street::Feature());
    features.Add(gohan::features::public_works::Feature());
    features.Add(gohan::features::map_editor::Feature());
    features.Add(gohan::features::gameplay::Feature());
    features.Add(gohan::features::resources::Feature());
    features.Add(gohan::features::movement::Feature());
    features.Add(gohan::features::actions::Feature());
    features.Add(gohan::features::drop_method::Feature());
    features.Add(gohan::features::field_touch::Feature());
    features.Add(gohan::features::shizue_skip::Feature());
    features.Add(gohan::features::day_change::Feature());
    features.Add(gohan::features::player_switch::Feature());
    features.Add(gohan::features::backup::Feature());
    features.Add(gohan::features::pretendo::Feature());
    // 島検索はサービス終了関数を純正の形で照合する。フレンドの観測フックはその後。
    features.Add(gohan::features::island_sessions::Feature());
    features.Add(gohan::features::best_friend::Feature());
    features.Add(gohan::features::island_overlay::Feature());
    features.Add(gohan::features::reactions_unlocks::Feature());
    for (auto bindings : {gohan::features::player::Bindings(), gohan::features::passport::Bindings(), gohan::features::field::Bindings(),
                          gohan::features::town::Bindings(), gohan::features::town::fruit::Bindings(), gohan::features::unlock_works::Bindings(), gohan::features::town::grass_type::Bindings(), gohan::features::town_street::Bindings(),
                          gohan::features::map_collapse::Bindings(), gohan::features::map_players::Bindings(), gohan::features::gameplay::Bindings(),
                          gohan::features::resources::Bindings(), gohan::features::movement::Bindings(),
                          gohan::features::actions::Bindings(), gohan::features::shizue_skip::Bindings(),
                          gohan::features::drop_method::Bindings(), gohan::features::field_touch::Bindings(), gohan::features::day_change::Bindings(), gohan::features::pocket_items::Bindings(),
                          gohan::features::hidden_items::Bindings(), gohan::features::drop_item::Bindings(), gohan::features::feet_name::Bindings(), gohan::features::player_call::Bindings(), gohan::features::badge::Bindings(),
                          gohan::features::public_works::Bindings(), gohan::features::map_editor::Bindings(),
                          gohan::features::inventory_options::Bindings(), gohan::features::chat::Bindings(),
                          gohan::features::pocket_trash::Bindings(), gohan::features::room_camera::Bindings(),
                          gohan::features::room_decorate::Bindings(), gohan::features::room_interior::Bindings(),
                          gohan::features::hhd_style::Bindings(), gohan::features::kanji::Bindings(),
                          gohan::features::player_switch::Bindings(), gohan::features::backup::Bindings(), gohan::features::pretendo::Bindings(),
                          gohan::features::island_sessions::Bindings(), gohan::features::best_friend::Bindings(),
                          gohan::features::island_overlay::Bindings(), gohan::features::reactions_unlocks::Bindings()}) {
        if (!gohan::features::menu_screen::BindItems(bindings.data(), bindings.size())) return 1;
    }
#ifdef GOHAN_DEV
    features.Add(gohan::world::ModelViewer::Feature());
    features.Add(gohan::features::world_dev::Feature());
    features.Add(gohan::features::motion_dev::Feature());
    features.Add(gohan::features::item_model::Feature());
    features.Add(gohan::features::switch_dev::Feature());
    features.Add(gohan::features::terrain::Feature());
    features.Add(gohan::features::grass::Feature());
    features.Add(gohan::features::radial::Feature());
    features.Add(gohan::features::view_dev::Feature());
    features.Add(gohan::features::item_pick::Feature()); // pocket_trash の後
    for (auto bindings : {gohan::features::world_dev::Bindings(), gohan::features::motion_dev::Bindings(), gohan::features::memory_dev::Bindings(), gohan::features::item_model::Bindings(), gohan::features::switch_dev::Bindings(), gohan::features::terrain::Bindings(), gohan::features::grass::Bindings(), gohan::features::radial::Bindings(),
                          gohan::features::view_dev::Bindings(), gohan::features::hhd_style::clone_tuning::Bindings(), gohan::features::item_pick::Bindings()})
        if (!gohan::features::menu_screen::BindItems(bindings.data(), bindings.size())) return 1;
#endif
    // 開発用の機能が、同じ判定の関数を元の形で照合する。その後に横取りする。
    features.Add(gohan::features::ground_place::Feature());
    if (const auto bindings = gohan::features::ground_place::Bindings(); !gohan::features::menu_screen::BindItems(bindings.data(), bindings.size())) return 1;
    if (!features.Add(gohan::features::menu_screen::Feature())) return 1; // 最後に足すので、枠があふれたらここで分かる
    // Select 単独は自前のメニューに譲る。Select+十字上は従来どおり CTRPF のメニュー。
    menu.OnOpening = OpenCtrpfMenu;
#ifdef GOHAN_DEV
    menu += new MenuEntry("状態を txt に書き出す", nullptr, gohan::features::status::Export,
                          "表示と同じ状態を設定ファイルと同じ場所に保存し、パスを表示します。");
    menu += new MenuEntry("開発: 入力の遮断 入・切", nullptr, ToggleInput,
                          "入力のフックを取り外し、再び導入します。結果は状態表示で確認できます。");
    menu += new MenuEntry("開発: 自前描画の入・切", nullptr, ToggleRenderer,
                          "下画面の枠と gohan を要求します。導入結果は状態表示で確認できます。");
    menu += new MenuEntry("開発: gohan のメニューの開閉", nullptr, ToggleGohanMenu,
                          "上画面の gohan のメニューを開閉します。Select 単独でも開閉できます。");
#endif
    features.WireAll();
    menu.Run();
    features.ShutdownAll();
    return 0;
}
} // namespace CTRPluginFramework
