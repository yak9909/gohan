"""しばふエディターのレイアウトの形・並び・自作の絵を確かめる。"""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/gohan_tools/codegen'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import grass_layout as layout  # noqa: E402
from test_terrain_layout import sections  # noqa: E402


def test_layout_is_well_formed():
    parts = sections(layout.main_layout())
    tags = [tag for tag, _ in parts]
    assert tags[:5] == [b'lyt1', b'txl1', b'fnl1', b'mat1', b'pan1'] and tags[-1] == b'grp1'
    assert tags.count(b'pas1') == tags.count(b'pae1')
    names = [body[12:28].rstrip(b'\0') for tag, body in parts if tag in (b'pan1', b'pic1', b'txt1')]
    assert len(names) == len(set(names))
    assert {name.encode() for name, *_ in layout.BUTTONS} <= set(names)


def test_map_pictures_stay_sharp():
    """にじませない絵（草の表・マスの線・ブラシの枠）は、拡大の仕方が 0（近い画素）。"""
    mat = dict(sections(layout.main_layout()))[b'mat1']
    modes = {}
    for at in struct.unpack_from(f'<{struct.unpack_from("<I", mat, 8)[0]}I', mat, 12):
        name = mat[at:at + 20].rstrip(b'\0').decode()
        if struct.unpack_from('<I', mat, at + 48)[0] & 3:
            modes[name] = mat[at + 54]
    assert {name: modes[name] for name in ('Town', 'TownN', 'Cells', 'Grid', 'Brush', 'Back')} == {'Town': 4, 'TownN': 0, 'Cells': 0, 'Grid': 1, 'Brush': 0, 'Back': 5}


def test_buttons_do_not_overlap_and_line_up():
    for i, (_, x, y, w, h) in enumerate(layout.BUTTONS):
        assert 0 <= x and x + w <= 320 and 0 <= y and y + h <= 240
        for _, x2, y2, w2, h2 in layout.BUTTONS[i + 1:]:
            assert x + w <= x2 or x2 + w2 <= x or y + h <= y2 or y2 + h2 <= y
    column = [layout.RECT[name] for name in ('un', 'gr', 'er', 'kd', 'ku', 'ok', 'cl')]
    assert min(r[0] for r in column) == 240 and max(r[0] + r[2] for r in column) == 317
    assert column[0][1] == 3 and column[-1][1] + column[-1][3] == 203  # 地図の枠と、上下の端がそろう
    corner = [layout.RECT[name] for name in ('ho', 'zi')]
    assert all(layout.MAP_X + layout.MAP_W - (x + w) == 4 for x, _, w, _ in corner)
    assert corner[0][1] - layout.MAP_Y == 4 and layout.MAP_Y + layout.MAP_H - (corner[1][1] + corner[1][3]) == 4


def test_pictures():
    for name, data in layout.images().items():
        width, height, kind, size = struct.unpack_from('<HHII', data, len(data) - 12)
        assert name.startswith('own_') and width == height and kind == 8 and size == width * height * 2 == len(data) - 40


def test_header_is_stable():
    assert layout.header() == layout.header()
