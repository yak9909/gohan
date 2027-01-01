#!/usr/bin/env python3
"""PC の C++20 コンパイラで core・menu・画面の接続をビルドして試験する。"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time


def run_commands(commands, root, jobs):
    """失敗を呼び出し元へ伝え、未着手のコマンドは取り消す。"""
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        pending = [pool.submit(subprocess.run, command, cwd=root, check=True) for command in commands]
        try:
            for future in as_completed(pending):
                future.result()
        except BaseException:
            for future in pending:
                future.cancel()
            raise


class BuildPlan:
    """今回の実行中だけ、ソースとコンパイル条件が同じオブジェクトを共有する。"""

    def __init__(self, root, directory, compiler, flags):
        self.root = root
        self.directory = directory
        self.compiler = compiler
        self.flags = tuple(flags)
        self.compiles = {}
        self.links = []
        self.source_count = 0

    def executable(self, sources, output, includes=('src',), defines=()):
        objects = []
        options = [self.compiler, *self.flags, *defines, *(f'-I{i}' for i in includes), '-Ibuild/gen', '-Itests/host']
        for source in sources:
            if Path(source).name.startswith('OBSOLETE_'):
                raise SystemExit(f'古い試験は動かせません: {source}（理由はファイルの先頭）')
            # 区切り文字が違う同じソースも共有する。include は順序ごと区別する。
            source = str((self.root / source).resolve())
            key = (*options, source)
            digest = hashlib.sha256(repr(key).encode('utf-8')).hexdigest()
            obj = self.directory / 'obj' / f'{Path(source).stem}-{digest}.o'
            self.compiles.setdefault(key, [*options, '-c', source, '-o', str(obj)])
            objects.append(str(obj))
            self.source_count += 1
        suffix = '.exe' if os.name == 'nt' else ''
        out = self.directory / (output + suffix)
        self.links.append([self.compiler, *self.flags, *objects, '-o', str(out)])
        return out

    def build(self, jobs):
        (self.directory / 'obj').mkdir(parents=True, exist_ok=True)
        # 前回の .o は再利用せず、ヘッダー・生成物・コンパイラの変更も必ず反映する。
        started = time.perf_counter()
        run_commands(self.compiles.values(), self.root, jobs)
        print(f'PC 試験 コンパイル: {time.perf_counter() - started:.2f} 秒 '
              f'({self.source_count} → {len(self.compiles)} ソース、{jobs} 並列)', flush=True)
        started = time.perf_counter()
        run_commands(self.links, self.root, jobs)
        print(f'PC 試験 リンク: {time.perf_counter() - started:.2f} 秒 ({len(self.links)} 本)', flush=True)


def main() -> int:
    started = time.perf_counter()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cxx', default=os.environ.get('HOST_CXX'))
    parser.add_argument('-j', '--jobs', type=int, default=os.cpu_count() or 1,
                        help='コンパイル・リンクの並列数（既定: CPU 数）')
    parser.add_argument('--bench-notice', action='store_true', help='通常の試験の代わりに通知の時間を測る')
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error('--jobs は 1 以上にしてください')
    compiler = args.cxx or shutil.which('g++') or shutil.which('clang++')
    if not compiler:
        parser.exit(1, 'PC 用の g++ または clang++ が必要です。\n')
    root = Path(__file__).resolve().parents[2]
    build = root / 'build/host'
    build.mkdir(parents=True, exist_ok=True)
    flags = ['-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror', '-fno-rtti', '-fno-exceptions', '-pthread']
    if args.bench_notice:
        subprocess.run([sys.executable, 'tests/host/bench_notice.py', '--cxx', compiler], cwd=root, check=True)
        return 0
    # 描画予算と字形を、最初のコンパイルより前に生成する。
    subprocess.run([sys.executable, 'tools/gohan_tools/codegen/ui.py'], cwd=root, check=True)
    subprocess.run([sys.executable, 'tools/gohan_tools/codegen/font_atlas.py'], cwd=root, check=True)
    subprocess.run([sys.executable, 'tools/gohan_tools/codegen/terrain_layout.py', '--out', 'build/gen/terrain_layout.hpp'], cwd=root, check=True)
    subprocess.run([sys.executable, 'tools/gohan_tools/codegen/grass_layout.py', '--out', 'build/gen/grass_layout.hpp'], cwd=root, check=True)
    subprocess.run([sys.executable, 'tools/gohan_tools/codegen/map_layout.py', '--out', 'build/gen/map_layout.hpp'], cwd=root, check=True)
    plan = BuildPlan(root, build, compiler, flags)
    build_exe = plan.executable
    executions = []

    def run(sources, output, includes=('src',), defines=(), args=()):
        out = build_exe(sources, output, includes, defines)
        executions.append([str(out), *args])

    hidden_exe = build_exe(['tests/host/test_hidden_icons.cpp', 'src/game/hidden_icon_archive.cpp',
                           'src/game/hidden_icons.cpp', 'src/game/lyt/icon_cache.cpp'], 'test_hidden_icons')
    executions.append([str(hidden_exe)])
    sys.path.insert(0, str(root / 'tools'))
    from gohan_tools.output import primary
    hidden_arc = primary(root) / 'out/sdmc/luma/plugins/gohan/common/hidden_item_icons.arc'
    if hidden_arc.is_file():
        executions.append([str(hidden_exe), str(hidden_arc)])
    run(['tests/host/test_jobs_files.cpp', 'src/core/jobs.cpp', 'src/core/files.cpp', 'src/core/frame.cpp'], 'test_jobs_files')
    run(['tests/host/test_romfs.cpp', 'src/game/romfs.cpp', 'src/game/romfs_self.cpp'], 'test_romfs')
    run(['tests/host/test_kanji_engine.cpp', 'src/game/kanji_engine.cpp', 'src/game/romfs.cpp'], 'test_kanji_engine')
    run(['tests/host/test_ctrpf_heap.cpp'], 'test_ctrpf_heap', ('tests/host/ctrpf_stubs', 'third_party/libctrpf/include'))
    run(['tests/host/test_chat_conversion.cpp', 'src/game/chat_conversion.cpp'], 'test_chat_conversion')
    run(['tests/host/test_keyboard_keys.cpp'], 'test_keyboard_keys')
    run(['tests/host/test_key_pictures.cpp', 'src/game/lyt/key_pictures.cpp', 'src/ui/candidate_bar_keys.cpp'], 'test_key_pictures')
    run(['tests/host/test_villager_walk.cpp'], 'test_villager_walk')
    run(['tests/host/test_villager_finder.cpp'], 'test_villager_finder')
    run(['tests/host/test_villager_match.cpp'], 'test_villager_match')
    run(['tests/host/test_item_model.cpp'], 'test_item_model')
    run(['tests/host/test_item_model_fetch.cpp'], 'test_item_model_fetch')
    run(['tests/host/test_player_anim.cpp'], 'test_player_anim')
    run(['tests/host/test_grass_copies.cpp'], 'test_grass_copies')
    run(['tests/host/test_switch_watch.cpp'], 'test_switch_watch')
    run(['tests/host/test_player_switch.cpp'], 'test_player_switch')
    run(['tests/host/test_player_switch_entry.cpp', 'src/features/player_switch/player_switch.cpp',
         'src/core/frame.cpp', 'src/core/utf.cpp'], 'test_player_switch_entry',
         ('tests/host/player_switch_fakes', 'src', 'build/host/gen-sample'))
    run(['tests/host/test_menu_load.cpp'], 'test_menu_load')
    run(['tests/host/test_terrain.cpp'], 'test_terrain')
    run(['tests/host/test_terrain_preview.cpp'], 'test_terrain_preview')
    run(['tests/host/test_pocket_select.cpp'], 'test_pocket_select')
    run(['tests/host/test_pocket_discard.cpp'], 'test_pocket_discard')
    run(['tests/host/test_pocket_trash.cpp'], 'test_pocket_trash')
    run(['tests/host/test_terrain_fit.cpp', 'src/game/romfs.cpp'], 'test_terrain_fit')
    run(['tests/host/test_terrain_marks.cpp', 'src/game/town_buildings_rules.cpp'], 'test_terrain_marks')
    run(['tests/host/test_terrain_editor.cpp', 'src/game/terrain_board.cpp'], 'test_terrain_editor')
    run(['tests/host/test_grass_editor.cpp', 'src/game/grass_board.cpp'], 'test_grass_editor')
    run(['tests/host/test_map_picture.cpp', 'src/game/map_picture.cpp', 'src/game/map_board.cpp'], 'test_map_picture')
    run(['tests/host/test_script_text.cpp'], 'test_script_text')
    run(['tests/host/test_radial.cpp'], 'test_radial')
    run(['tests/host/test_item_model_pick.cpp', 'src/game/model_preview_math.cpp'], 'test_item_model_pick')
    run(['tests/host/test_villager_chop.cpp'], 'test_villager_chop')
    run(['tests/host/test_villager_drop.cpp'], 'test_villager_drop')
    run(['tests/host/test_villager_dig.cpp'], 'test_villager_dig')
    run(['tests/host/test_villager_nurture.cpp'], 'test_villager_nurture')
    run(['tests/host/test_kanji_bar.cpp', 'src/features/kanji/bar.cpp'], 'test_kanji_bar')
    run(['tests/host/test_kanji_ime.cpp', 'src/features/kanji/ime.cpp', 'src/features/kanji/bar.cpp', 'src/ui/candidate_bar_keys.cpp', 'src/core/input_block.cpp',
         'src/core/frame.cpp', 'src/core/format.cpp'], 'test_kanji_ime', ('src', 'build/gen'))
    item_sources = ['tests/host/test_p3_items.cpp', 'src/game/item_names_parse.cpp', 'src/game/pocket_items.cpp',
                    'src/core/files.cpp', 'src/core/jobs.cpp', 'src/core/frame.cpp', 'src/core/utf.cpp', 'src/game/romfs.cpp']
    item_exe = build_exe(item_sources, 'test_p3_items')
    executions.append([str(item_exe)])
    # 本物の名前表は手元の設定がある場合だけ追加で読む。合成 MSBT は常に試す。
    import tomllib
    local = root / 'gohan.local.toml'
    if local.exists():
        config = tomllib.loads(local.read_text(encoding='utf-8-sig')).get('rom', {})
        for key in ('acnl_update_romfs', 'acnl_base_romfs'):
            folder = config.get(key)
            if folder:
                path = Path(folder) / 'Script/Str/STR_Item_name.umsbt'
                if path.is_file():
                    executions.append([str(item_exe), str(path)])
    
    run(['tests/host/test_core.cpp', 'src/core/format.cpp', 'src/core/utf.cpp',
         'src/core/frame.cpp', 'src/core/feature.cpp'], 'test_core')
    run(['tests/host/test_day_change.cpp', 'src/game/patch_set.cpp', 'src/game/shizue_skip.cpp'], 'test_day_change')
    run(['tests/host/test_patch_set.cpp', 'src/game/patch_set.cpp', 'src/game/weather.cpp'], 'test_patch_set')
    run(['tests/host/test_hook_batch.cpp', 'src/game/hook_batch.cpp', 'src/game/patch_set.cpp'], 'test_hook_batch')
    run(['tests/host/test_p2_rules.cpp', 'src/game/player_motion.cpp', 'src/game/player_actions.cpp',
         'src/game/shizue_skip.cpp', 'src/game/memory.cpp'], 'test_p2_rules')
    run(['tests/host/test_field_caves.cpp', 'src/game/field_caves.cpp'], 'test_field_caves', ('src', 'tests/host'))
    run(['tests/host/test_encrypted_value.cpp', 'src/game/encrypted_value.cpp'], 'test_encrypted_value')
    run(['tests/host/test_town_rules.cpp', 'src/game/town_buildings_rules.cpp'], 'test_town_rules')
    run(['tests/host/test_town_fruit.cpp'], 'test_town_fruit')
    run(['tests/host/test_card_native.cpp', 'src/game/card_native.cpp'], 'test_card_native')
    run(['tests/host/test_card_touch.cpp', 'src/game/card_touch.cpp'], 'test_card_touch')
    run(['tests/host/test_card_edit.cpp', 'src/game/card_edit.cpp'], 'test_card_edit')
    run(['tests/host/test_card_register.cpp', 'src/game/card_register.cpp'], 'test_card_register')
    run(['tests/host/test_card_dream.cpp', 'src/game/card_dream.cpp'], 'test_card_dream')
    run(['tests/host/test_card_country.cpp', 'src/game/card_country.cpp'], 'test_card_country')
    run(['tests/host/test_card_edit_native.cpp', 'src/game/card_edit.cpp', 'src/game/card_edit_native.cpp'], 'test_card_edit_native')
    run(['tests/host/test_backup_data.cpp', 'src/game/backup_data.cpp', 'src/core/utf.cpp'], 'test_backup_data')
    store = ['src/features/backup/store.cpp', 'src/game/backup_data.cpp', 'src/core/utf.cpp', 'src/core/files.cpp', 'src/core/jobs.cpp', 'src/core/frame.cpp']
    run(['tests/host/test_backup_store.cpp', *store], 'test_backup_store')
    run(['tests/host/test_backup_flow.cpp', 'src/features/backup/backup.cpp', 'src/core/input_block.cpp', *store], 'test_backup_flow',
        ('tests/host/backup_fakes', 'src', 'build/host/gen-sample'))
    shutdown_exe = build_exe(['tests/host/test_card_shutdown.cpp', 'src/features/passport/passport.cpp',
                              'src/core/frame.cpp', 'src/game/card_shutdown.cpp'],
                             'test_card_shutdown', ('tests/host/card_shutdown_fakes', 'src', 'build/host/gen-sample'))
    executions.append([str(shutdown_exe)])
    for scenario in ('exit', 'active-exit', 'stale', 'wire-exit'):
        executions.append([str(shutdown_exe), scenario])
    run(['tests/host/test_map_editor_rules.cpp', 'src/features/map_editor/rules.cpp'], 'test_map_editor_rules')
    run(['tests/host/test_inventory_options.cpp', 'src/game/inventory_options_rules.cpp'], 'test_inventory_options')
    run(['tests/host/test_chat_commands.cpp'], 'test_chat_commands')
    run(['tests/host/test_chat_screen.cpp'], 'test_chat_screen')
    run(['tests/host/test_closet.cpp'], 'test_closet')
    run(['tests/host/test_hhd_style.cpp'], 'test_hhd_style')
    run(['tests/host/test_clone_math.cpp'], 'test_clone_math')
    run(['tests/host/test_cgfx_models.cpp'], 'test_cgfx_models')
    run(['tests/host/test_look_packets.cpp'], 'test_look_packets')
    run(['tests/host/test_player_call.cpp', 'src/game/player_call.cpp'], 'test_player_call')
    run(['tests/host/test_drop.cpp'], 'test_drop')
    run(['tests/host/test_map_collapse.cpp'], 'test_map_collapse')
    run(['tests/host/test_map_players.cpp'], 'test_map_players')
    run(['tests/host/test_street_progress.cpp', 'src/game/street_progress.cpp'], 'test_street_progress')
    run(['tests/host/test_street_entry.cpp', 'src/features/town_street/town_street.cpp', 'src/game/street_progress.cpp',
         'src/core/frame.cpp'], 'test_street_entry', ('tests/host/street_fakes', 'src', 'build/host/gen-sample'))
    run(['tests/host/test_unlock_works.cpp', 'src/features/unlock_works/unlock_works.cpp'], 'test_unlock_works', ('src', 'build/host/gen-sample'))
    run(['tests/host/test_town_grass_type.cpp', 'src/features/town/grass_type.cpp'], 'test_town_grass_type', ('src', 'build/host/gen-sample'))
    run(['tests/host/test_badge.cpp', 'src/game/badge.cpp', 'src/game/patch_set.cpp',
         'src/features/badge/badge.cpp'], 'test_badge', ('src', 'build/host/gen-sample'))
    run(['tests/host/test_trap_patch.cpp', 'src/game/cheats.cpp', 'src/game/patch_set.cpp',
         'src/game/field_caves.cpp', 'src/game/weather.cpp'], 'test_trap_patch')
    run(['tests/host/test_particle_guard.cpp'], 'test_particle_guard')
    run(['tests/host/test_field_share.cpp'], 'test_field_share')
    run(['tests/host/test_pretendo.cpp'], 'test_pretendo')
    run(['tests/host/test_pretendo_entry.cpp', 'src/features/pretendo/pretendo.cpp', 'src/core/frame.cpp', 'src/core/format.cpp',
         'src/menu/notice.cpp', 'build/host/gen-sample/menu_table.cpp'], 'test_pretendo_entry', ('src', 'build/host/gen-sample'))
    run(['tests/host/test_memory_image.cpp'], 'test_memory_image')
    run(['tests/host/test_room_camera.cpp'], 'test_room_camera')
    run(['tests/host/test_room_trash.cpp'], 'test_room_trash')
    run(['tests/host/test_room_interior.cpp', 'src/core/files.cpp', 'src/core/jobs.cpp', 'src/core/frame.cpp'], 'test_room_interior')
    run(['tests/host/test_room_catalog.cpp', 'src/game/page_slider.cpp', 'src/game/room_items.cpp'], 'test_room_catalog',
        ('src', 'build/gen'))
    run(['tests/host/test_map_editor_touch.cpp', 'src/features/map_editor/touch.cpp', 'src/features/map_editor/rules.cpp'],
        'test_map_editor_touch')
    run(['tests/host/test_building_shapes.cpp', 'src/game/building_shapes_rules.cpp', 'src/game/town_buildings_rules.cpp'],
        'test_building_shapes')
    run(['tests/host/test_game_font.cpp', 'src/game/game_font.cpp'], 'test_game_font')
    run(['tests/host/test_desktop.cpp', 'src/menu/desktop_state.cpp', 'src/menu/pointer.cpp', 'src/menu/desktop_layout.cpp',
         'src/ui/sfx/sfx.cpp'],
        'test_desktop', ('src', 'build/gen'))
    for dev in (False, True):
        run(['tests/host/test_frame_timing.cpp', 'src/core/format.cpp'],
            'test_frame_timing_dev' if dev else 'test_frame_timing',
            defines=('-DGOHAN_DEV=1',) if dev else ())
        run(['tests/host/test_status.cpp', 'src/features/status/status.cpp', 'src/core/format.cpp', 'src/menu/persist_status.cpp'],
            'test_status_dev' if dev else 'test_status', ('tests/host/status_fakes', 'src'),
            ('-DGOHAN_DEV=1',) if dev else ())
    run(['tests/host/test_input_block.cpp', 'src/core/input_block.cpp'], 'test_input_block')
    run(['tests/host/test_input_filter.cpp', 'src/game/input_filter.cpp'], 'test_input_filter')
    run(['tests/host/test_frame_hook.cpp', 'src/game/frame_hook.cpp', 'src/core/frame.cpp'],
        'test_frame_hook', ('tests/host/fakes', 'src'))
    run(['tests/host/test_input_hook.cpp', 'src/game/input_hook.cpp', 'src/game/input_filter.cpp',
         'src/core/input_block.cpp', 'src/core/format.cpp'], 'test_input_hook',
        ('tests/host/fakes', 'src'), ('-DGOHAN_DEV=1',))

    # 描画。
    renderer = [str(path.relative_to(root)) for path in sorted((root / 'src/ui/renderer').glob('*.cpp'))]
    background = ['src/game/title_background.cpp', 'src/game/title_background_io.cpp', 'src/game/title_background_self.cpp', 'src/game/romfs.cpp', 'src/game/romfs_self.cpp']
    renderer += background + ['src/game/game_font.cpp']
    run(['tests/host/test_title_background.cpp', *background], 'test_title_background')
    run(['tests/host/test_selection_compositor.cpp', *background], 'test_selection_compositor')
    run(['tests/host/test_title_background.cpp', *background], 'test_title_background_self',
        ('tests/host/romfs_fakes', 'src'), ('-D__3DS__',))
    run(['tests/host/test_renderer.cpp', 'src/core/frame.cpp', 'src/core/feature.cpp', 'src/core/utf.cpp', *renderer],
        'test_renderer', ('src', 'build/gen'))
    run(['tests/host/test_candidate_bar.cpp', 'src/ui/candidate_bar.cpp', 'src/ui/candidate_bar_keys.cpp', 'src/core/frame.cpp', 'src/core/feature.cpp', 'src/core/utf.cpp', *renderer],
        'test_candidate_bar', ('src', 'build/gen', 'tests/host'))
    run(['tests/host/test_feet_name.cpp', 'src/features/feet_name/feet_name.cpp', 'src/ui/feet_label.cpp', 'src/core/frame.cpp', 'src/core/feature.cpp',
         'src/core/utf.cpp', 'src/menu/notices.cpp', 'src/menu/surface.cpp', *renderer], 'test_feet_name', ('src', 'build/host/gen-sample', 'tests/host'))
    run(['tests/host/test_island_overlay.cpp', 'src/features/island_overlay/island_overlay.cpp', 'src/ui/island_overlay.cpp',
         'src/core/frame.cpp', 'src/core/feature.cpp', 'src/core/utf.cpp', *renderer], 'test_island_overlay',
        ('src', 'build/host/gen-sample', 'tests/host'))
    # ゲームの描画の層: 資源・Pane の木・ノード・導入と取り外し。ゲームの API は代役で受ける。
    lyt = ['src/game/lyt/engine.cpp', 'src/game/lyt/scene.cpp', 'src/game/lyt/nodes.cpp',
           'src/game/lyt/recording_resources.cpp', 'src/game/lyt/icon_cache.cpp', 'src/game/lyt/key_pictures.cpp',
           'src/game/game_font.cpp']
    run(['tests/host/test_lyt_renderer.cpp', 'src/game/lyt/renderer.cpp', 'src/game/lyt/verification.cpp', *lyt],
        'test_lyt_renderer', ('tests/host/lyt_fakes', 'tests/host', 'src'))
    run(['tests/host/test_lyt_resources.cpp', 'src/game/lyt/recording_resources.cpp', 'src/game/lyt/icon_cache.cpp',
         'src/game/lyt/key_pictures.cpp'],
        'test_lyt_resources', ('tests/host', 'src'))
    run(['tests/host/test_lyt_engine.cpp', *lyt], 'test_lyt_engine', ('tests/host', 'src'))
    run(['tests/host/test_lyt_selection.cpp', *lyt], 'test_lyt_selection', ('tests/host', 'src'))

    # メニュー: 試験用の spec と、製品の spec に見本の項目を足した物から、それぞれ表を生成して試験する。
    codegen = root / 'tools/gohan_tools/codegen/menu.py'
    engine = ['src/menu/engine_core.cpp', 'src/menu/engine_edit.cpp', 'src/menu/engine_action.cpp',
              'src/menu/engine_input.cpp', 'src/menu/engine_view.cpp', 'src/menu/engine_settings.cpp', 'src/menu/engine_persist.cpp',
              'src/menu/persist.cpp', 'src/menu/hotkey.cpp', 'src/menu/notice.cpp', 'src/menu/value_text.cpp', 'src/core/format.cpp']
    run(['tests/host/test_menu_motion.cpp'], 'test_menu_motion')
    run(['tests/host/test_crash_report.cpp', 'src/core/crash_report.cpp', 'src/core/format.cpp'], 'test_crash_report')
    run(['tests/host/test_field_flat.cpp'], 'test_field_flat')
    run(['tests/host/test_field_orbit.cpp'], 'test_field_orbit')
    run(['tests/host/test_field_view.cpp'], 'test_field_view')
    # 画面（帯・説明・ダイアログ・入力の枠・通知）。描画先は代役で受ける。
    screen = ['src/menu/surface.cpp', 'src/menu/notices.cpp', 'src/menu/panel.cpp', 'src/menu/modal.cpp', 'src/menu/number_pad.cpp',
              'src/menu/action_list.cpp', 'src/menu/reorder.cpp', 'src/menu/shell.cpp']
    for name, spec, tests in (
            ('test', ['tests/host/fixtures/menu_test.toml'],
             (('tests/host/test_menu.cpp', ['src/menu/desktop_dialog.cpp', 'src/menu/surface.cpp']),
              ('tests/host/test_menu_entry.cpp', screen))),
            ('sample', ['spec/menu.toml', '--extra', 'tests/host/fixtures/menu_sample.toml'],
             (('tests/host/test_menu_sample.cpp', ['tests/host/menu/sample_items.cpp']),
              ('tests/host/test_menu_shell.cpp', ['tests/host/menu/sample_items.cpp', *screen]),
              ('tests/host/test_menu_actions.cpp', ['tests/host/menu/sample_items.cpp', *screen]),
              ('tests/host/test_menu_reorder.cpp', ['tests/host/menu/sample_items.cpp', *screen]),
              ('tests/host/test_menu_settings.cpp', ['tests/host/menu/sample_items.cpp', *screen]),
              ('tests/host/test_menu_persist.cpp', ['tests/host/menu/sample_items.cpp'])))):
        gen = build / f'gen-{name}'
        subprocess.run([sys.executable, str(codegen), '--spec', *spec, '--out', str(gen)], cwd=root, check=True)
        for test, extra in tests:
            run([test, *engine, *extra, str(gen.relative_to(root) / 'menu_table.cpp')],
                Path(test).stem, ('src', 'tests/host', str(gen.relative_to(root))))

    cheat_features = ['src/features/player/player.cpp', 'src/features/field/field.cpp',
                      'src/features/town/town.cpp', 'src/features/gameplay/gameplay.cpp',
                      'src/features/resources/resources.cpp']
    run(['tests/host/test_cheat_features.cpp', *cheat_features, *engine, 'tests/host/menu/sample_items.cpp',
         'build/host/gen-sample/menu_table.cpp'], 'test_cheat_features',
        ('src', 'build/host/gen-sample'))

    run(['tests/host/test_p2_features.cpp', 'src/features/movement/movement.cpp',
         'src/features/actions/actions.cpp',
         'src/features/shizue_skip/shizue_skip.cpp', 'src/game/player_motion.cpp',
         'src/core/input_block.cpp', 'src/core/frame.cpp', *engine,
         'build/host/gen-sample/menu_table.cpp'], 'test_p2_features', ('src', 'build/host/gen-sample'))

    run(['tests/host/test_p3_features.cpp', 'src/features/pocket_items/pocket_items.cpp',
         'src/features/hidden_items/hidden_items.cpp', 'src/features/drop_item/drop_item.cpp',
         'src/game/item_names.cpp', 'src/game/item_names_parse.cpp', 'src/game/romfs.cpp',
         'src/core/files.cpp', 'src/core/jobs.cpp', 'src/core/frame.cpp', 'src/core/utf.cpp', *engine,
         'build/host/gen-sample/menu_table.cpp'], 'test_p3_features', ('src', 'build/host/gen-sample'))

    run(['tests/host/test_native_panels.cpp', 'src/ui/bottom_screen_panel.cpp',
         'src/ui/lists/catalog_list.cpp', 'src/ui/game_label.cpp', 'src/game/lyt/arc_layout.cpp', 'src/game/heap.cpp',
         'src/game/catalog_layout.cpp', 'src/game/lyt/bclyt_edit.cpp',
         'src/game/native_input_core.cpp', 'src/game/native_input.cpp'],
        'test_native_panels', ('src',))
    # P4a-1: 下画面の土台の純粋な部分（書き戻し・仮想表・bclyt 編集・Lease の段・入力注入・一覧）。
    run(['tests/host/test_p4a1.cpp', 'src/game/lyt/bclyt_edit.cpp',
         'src/game/native_input_core.cpp', 'src/game/native_input.cpp', 'src/game/lyt/arc_layout.cpp', 'src/game/heap.cpp',
         'src/ui/lease/bottom_screen_lease_core.cpp', 'src/game/bottom_screen_state.cpp'], 'test_p4a1', ('src',), ('-DGOHAN_DEV=1',))
    run(['tests/host/test_p4a2.cpp', 'src/world/scene_resources.cpp',
         'src/game/material_tint.cpp', 'src/game/memory.cpp', 'src/world/fgobj_draw_hook.cpp',
         'src/core/frame.cpp', 'src/world/unit_cursor.cpp'], 'test_p4a2')
    run(['tests/host/test_preview.cpp', 'src/world/preview.cpp', 'src/world/scene_resources.cpp',
         'src/core/jobs.cpp', 'src/core/frame.cpp'], 'test_preview')
    run(['tests/host/test_reactions_unlocks.cpp'], 'test_reactions_unlocks')
    run(['tests/host/test_reactions_unlocks_entry.cpp', 'src/features/reactions_unlocks/reactions_unlocks.cpp',
         'src/core/frame.cpp'], 'test_reactions_unlocks_entry', ('tests/host/reactions_unlocks_fakes', 'src', 'build/host/gen-sample'))
    run(['tests/host/test_no_player_push.cpp', 'src/game/no_player_push.cpp', 'src/game/patch_set.cpp'], 'test_no_player_push')
    run(['tests/host/test_unlock_catalog.cpp'], 'test_unlock_catalog')
    run(['tests/host/test_unlock_songs.cpp'], 'test_unlock_songs')
    run(['tests/host/test_unlock_book.cpp'], 'test_unlock_book')
    run(['tests/host/test_unlock_machine.cpp'], 'test_unlock_machine')
    run(['tests/host/test_unlock_boat.cpp'], 'test_unlock_boat')
    run(['tests/host/test_reaction_book.cpp'], 'test_reaction_book')
    run(['tests/host/test_best_friend.cpp'], 'test_best_friend')
    run(['tests/host/test_island_search.cpp'], 'test_island_search')
    run(['tests/host/test_island_player_search.cpp'], 'test_island_player_search')
    run(['tests/host/test_island_player_search_entry.cpp', 'src/features/island_sessions/player_search.cpp', 'src/core/format.cpp'],
        'test_island_player_search_entry', ('tests/host/player_search_fakes', 'src', 'build/host/gen-sample', 'build/gen'),
        defines=('-DGOHAN_DEV',))
    run(['tests/host/test_island_test_trip.cpp'], 'test_island_test_trip')
    run(['tests/host/test_island_test_observe.cpp', 'src/game/island_test_observe.cpp'],
        'test_island_test_observe', defines=('-DGOHAN_DEV',))
    run(['tests/host/test_island_join.cpp'], 'test_island_join')
    run(['tests/host/test_island_village_list.cpp'], 'test_island_village_list')
    run(['tests/host/test_island_matching.cpp'], 'test_island_matching')
    island_entry = build_exe(['tests/host/test_island_sessions_entry.cpp', 'src/features/island_sessions/island_sessions.cpp',
         'src/core/frame.cpp', 'src/core/input_block.cpp'], 'test_island_sessions_entry', ('src', 'build/host/gen-sample'))
    for mode in ((), ('shutdown',), ('stalled',), ('joining',), ('refresh',)):
        executions.append([str(island_entry), *mode])
    island_entry_dev = build_exe(['tests/host/test_island_sessions_entry.cpp', 'src/features/island_sessions/island_sessions.cpp',
         'src/core/frame.cpp', 'src/core/input_block.cpp'], 'test_island_sessions_entry_dev',
         ('src', 'build/host/gen-sample'), defines=('-DGOHAN_DEV',))
    executions.append([str(island_entry_dev)])
    run(['tests/host/test_bottom_screen_lease.cpp', 'src/ui/lease/bottom_screen_lease.cpp',
         'src/ui/lease/bottom_screen_lease_core.cpp', 'src/core/frame.cpp'],
        'test_bottom_screen_lease')
    # 次の起動に持ち越す物の保存の時機（CTRPF に依存しない判断と、写しの受け渡し）。
    run(['tests/host/test_menu_save.cpp', 'src/features/menu_screen/persist_policy.cpp',
         'src/features/menu_screen/persist_image.cpp'], 'test_menu_save', ('src',))
    # ゲーム中のメニュー: 毎フレームの処理から描画指示まで。入力・時計・ゲーム側の描画・次の起動の保存は代役。
    game_menu = ['src/features/menu_screen/menu_screen.cpp', 'src/ui/pick_bar.cpp', 'src/ui/candidate_bar.cpp',
                 'src/ui/feet_label.cpp', 'src/ui/island_overlay.cpp',
                 'src/ui/candidate_bar_keys.cpp', 'src/ui/input/buttons.cpp',
                 'tests/host/input_hook_stub.cpp', 'src/core/input_block.cpp',
                 'src/core/frame.cpp', 'src/core/utf.cpp', *engine, *screen, 'tests/host/menu/sample_items.cpp', *renderer,
                 'build/host/gen-sample/menu_table.cpp', 'src/features/menu_screen/persist_image.cpp',
                 'src/features/menu_screen/persist_policy.cpp', 'src/menu/persist_status.cpp',
                 'src/features/menu_screen/desktop_session.cpp', 'src/menu/desktop_state.cpp', 'src/menu/pointer.cpp',
                 'src/menu/desktop_paint.cpp', 'src/menu/desktop_layout.cpp', 'src/menu/desktop_context.cpp',
                 'src/ui/sfx/sfx.cpp', 'src/menu/desktop_dialog.cpp']
    run(['tests/host/test_menu_screen.cpp', *game_menu],
        'test_menu_screen', ('tests/host/fakes', 'src', 'build/host/gen-sample', 'build/gen'))
    # 次の起動の戻しと保存の時機: 起動の状態（空・壊れた欄・正しい欄）と、保存の流れを、別の起動で試す。
    persist_exe = build_exe(['tests/host/test_menu_screen_persist.cpp', *game_menu], 'test_menu_screen_persist',
                            ('tests/host/fakes', 'src', 'build/host/gen-sample', 'build/gen'))
    for scenario in ('empty', 'broken', 'valid', 'save', 'shutdown-gate', 'shutdown-task',
                     'exit-clean', 'exit-stuck', 'exit-finishes', 'exit-gate', 'exit-before-wire', 'exit-keep'):
        executions.append([str(persist_exe), scenario])
    # 描く文字がすべて字形の表にあるか（無い文字は実機で何も出ない）。
    run(['tests/host/test_menu_scenes.cpp', 'src/core/frame.cpp', 'src/core/utf.cpp', *engine, *screen,
         'tests/host/menu/sample_items.cpp', *renderer, 'build/host/gen-sample/menu_table.cpp'],
        'test_menu_scenes', ('src', 'tests/host', 'build/host/gen-sample', 'build/gen'))
    print(f'PC 試験 生成・計画: {time.perf_counter() - started:.2f} 秒', flush=True)
    plan.build(args.jobs)
    stage = time.perf_counter()
    # 実行順と、永続化の各シナリオを別プロセスで起動する条件は維持する。
    for command in executions:
        subprocess.run(command, cwd=root, check=True)
    print(f'PC 試験 実行: {time.perf_counter() - stage:.2f} 秒 ({len(executions)} 回)', flush=True)
    # プレビューも実際の feature・入力・Canvas を通し、全台本の描画内容を照合する。
    stage = time.perf_counter()
    subprocess.run([sys.executable, 'tools/preview.py', '--cxx', compiler,
                    '--jobs', str(args.jobs), '--no-rom', '--out', str(build / 'preview')], cwd=root, check=True)
    print(f'PC 試験 プレビュー全体: {time.perf_counter() - stage:.2f} 秒', flush=True)
    print(f'PC 試験 合計: {time.perf_counter() - started:.2f} 秒', flush=True)
    print('PC 試験: 書式・UTF・Mailbox・Request・毎フレーム・終了順序（描画の排出はフックを止める前）・'
          '照合と前提の不足による導入の拒否・資源の失敗時巻き戻し・反復の確保と解放・束縛中の解放拒否・'
          'Pane の木と Layout ノードの組み立て・登録の取り下げと排出・画面ごとの確定・'
          '描画指示の範囲・順序・文字枠・メニューのエンジンの規則と見本の結び付け・'
          '動きの部品・タッチのスクロール・メニューの画面（開閉・行・タッチ・ダイアログ・入力の枠・通知）・'
          '描く文字の字形と描画の予算・ゲーム中の入力から描画指示までを確認しました。')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
