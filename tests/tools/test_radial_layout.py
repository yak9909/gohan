"""ラジアルメニューのレイアウトを確かめる。"""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/gohan_tools/codegen'))
import radial_layout as layout  # noqa: E402
from test_terrain_layout import sections  # noqa: E402


def test_layout_is_well_formed():
    parts = sections(layout.layout())
    assert struct.unpack_from('<f', dict(parts)[b'lyt1'], 12)[0] == 400
    names = [body[12:28].rstrip(b'\0').decode() for tag, body in parts if tag in (b'pan1', b'pic1', b'txt1')]
    assert len(names) == len(set(names)) and {'N_All', 'Cross'} | {f'{k}{i}' for k in 'NGL' for i in range(len(layout.SLOTS))} <= set(names)
    assert [tag for tag, _ in parts].count(b'pas1') == [tag for tag, _ in parts].count(b'pae1')


def test_buttons_fit_the_screen_and_do_not_touch():
    reach = layout.GLOW * 1.15  # 選んだ時の大きさ
    places = [layout.place(i) for i in range(len(layout.SLOTS))]
    assert places[0][1] < layout.CENTRE[1] and places[1][0] > layout.CENTRE[0]  # 上から時計回り
    for i, (x, y) in enumerate(places):
        assert reach < x < 400 - reach and reach < y < 240 - reach
        assert layout.RADIUS - reach > 0 and layout.RADIUS + reach < layout.BACK
        for u, v in places[:i]:
            assert ((x - u) ** 2 + (y - v) ** 2) ** .5 > reach + layout.RIM


def test_name_is_below_the_ring():
    assert layout.CENTRE[1] + layout.BACK < layout.TEXT_Y - layout.TEXT_SIZE / 2 and layout.TEXT_Y + layout.TEXT_SIZE / 2 <= 238


def test_icons_are_square():
    assert all(len(rows) == 32 and all(len(row) == 32 for row in rows) for rows in layout.ICONS.values())
    assert layout.header() == layout.header()
