"""起動時に登録する物の数が、固定の枠に収まるかをソースから数える。

枠があふれると main が途中で抜け、実機では起動直後に画面が光って止まる。PC の試験は main を動かさないので、ここで見つける。
"""
from pathlib import Path
import re

SRC = Path(__file__).resolve().parents[2] / 'src'


def limit(name):
    text = (SRC / 'core/limits.hpp').read_text(encoding='utf-8')
    return int(re.search(rf'std::size_t {name} = (\d+);', text)[1])


def count(pattern, files):
    return sum(len(re.findall(pattern, path.read_text(encoding='utf-8'))) for path in files)


def test_features_fit():
    used = count(r'\bfeatures\.Add\(', [SRC / 'main.cpp'])
    assert used > 40  # 書き方が変わって数えられなくなったら気付く
    assert used <= limit('Features')


def test_frame_steps_fit():
    used = count(r'frame::Global\(\)\.Add\(', SRC.rglob('*.cpp'))
    assert used > 30
    assert used <= limit('FrameSteps')


def test_input_block_owners_fit():
    used = count(r'Global\(\)\.Acquire\("', SRC.rglob('*.cpp')) + 1  # 内蔵の SELECT 用
    assert used > 15
    assert used <= limit('InputBlockOwners')


def test_game_hooks_fit():
    """HookSpec は { {番地, 長さ, CRC}, reinterpret_cast<...>(受け手), ... } の形。受け手の数を、宣言の中だけで数える。"""
    used = 0
    for path in (SRC / 'game').rglob('*.cpp'):
        for spec in re.findall(r'const HookSpec \w+(?:\[\])?\s*(?:=\s*)?\{.*?\};', path.read_text(encoding='utf-8'), re.S):
            used += len(re.findall(r'(?:reinterpret_cast<[\w:]+>|\bAddr)\(', spec))
    assert used > 40
    assert used <= limit('GameHooks')


def test_exit_stops_saving_before_features():
    """終了で機能が自分から OFF になるより先に、新しい保存を止める。後だと、その OFF が次の起動に残る。"""
    main = (SRC / 'main.cpp').read_text(encoding='utf-8')
    handler = main[main.index('void OnProcessEvent('):main.index('} // namespace\n')]
    stops = re.findall(r'gohan::([\w:]+)\(\);', handler)
    assert stops[0] == 'features::menu_screen::RequestStopSaving'
    assert 'features::menu_screen::StopSavingForExit' in stops


def test_island_search_checks_before_friend_hook():
    """純正の停止関数を照合してから、その入口に観測フックを付ける。終了は逆順。"""
    main = (SRC / 'main.cpp').read_text(encoding='utf-8')
    assert main.index('features.Add(gohan::features::island_sessions::Feature())') < main.index('features.Add(gohan::features::best_friend::Feature())')