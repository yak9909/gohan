"""書体の字の一覧を作る道具。書体は、字の表だけを持つ自作の小さなファイルで代える。"""
import importlib.util
from pathlib import Path
import struct
import sys

SPEC = importlib.util.spec_from_file_location('gohan_game_glyphs', Path(__file__).resolve().parents[2] / 'tools/game_glyphs.py')
tool = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = tool
SPEC.loader.exec_module(tool)


def cmap(first, last, method, table):
    return struct.pack('<4sIHHHHI', b'CMAP', 20 + len(table), first, last, method, 0, 0) + table


def font():
    direct = cmap(ord('a'), ord('c'), 0, struct.pack('<HH', 0, 0))
    listed = cmap(ord('あ'), ord('う'), 1, struct.pack('<6H', 5, 0xFFFF, 0xFFFF, 0xFFFF, 6, 0))  # あぃいぅう
    pairs = cmap(0, 0xFFFF, 2, struct.pack('<5H', 2, ord('家'), 7, ord('没'), 0xFFFF) + b'\0\0')
    blocks = direct + listed + pairs
    return struct.pack('<4sHHIII', b'CFNT', 0xFEFF, 20, 0, 20 + len(blocks), 3) + blocks


def test_font_characters():
    assert tool.font_characters(font()) == set('abcあう家')


def test_list_is_written_only_when_every_character_exists(tmp_path, capsys):
    path = tmp_path / 'font.bcfnt'
    path.write_bytes(font())
    source = tmp_path / 'src/a.cpp'
    source.parent.mkdir()
    (tmp_path / 'spec').mkdir()
    (tmp_path / 'tools').mkdir()
    source.write_text('auto x = "家あ"; // 没', encoding='utf-8')
    args = ['--root', str(tmp_path), '--font', str(path)]
    assert tool.main(args) == 0
    listed = tmp_path / tool.check.GLYPHS
    assert tool.check.load_glyphs(listed.read_bytes()) == set('家あ')
    before = listed.read_bytes()
    source.write_text('auto x = "没う";', encoding='utf-8')
    assert tool.main(args) == 1 and listed.read_bytes() == before
    assert '没' in capsys.readouterr().out
    assert tool.main([*args, '家']) == 0 and tool.main([*args, '没']) == 1
    assert tool.main(['--root', str(tmp_path)]) == 2
