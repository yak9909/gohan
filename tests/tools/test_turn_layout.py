"""モデルを選ぶカタログに重ねる物のレイアウトを確かめる。"""
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/gohan_tools/codegen'))
import terrain_layout as base  # noqa: E402
import turn_layout as layout  # noqa: E402
from test_terrain_layout import sections  # noqa: E402


def test_layouts_are_well_formed():
    for data, width, names in ((layout.tab_layout(), 320, {'Dim', 'N_Tabs', 'tb0', 's0', 'w0', 't0', 'x0', 'y0'}), (layout.text_layout(), 400, {'N0', 'N1', 't0', 't1', 'r00', 'r14'})):
        parts = sections(data)
        assert struct.unpack_from('<f', dict(parts)[b'lyt1'], 12)[0] == width
        found = [body[12:28].rstrip(b'\0').decode() for tag, body in parts if tag in (b'pan1', b'pic1', b'txt1')]
        assert len(found) == len(set(found)) and names <= set(found)


def test_text_starts_at_the_same_margin():
    """左の余白は 8 画素、左揃え。2 行とも名札（上の端が 222）より上。"""
    for tag, body in sections(layout.text_layout()):
        if tag == b'txt1':
            assert body[82 + 2] == 3 and struct.unpack_from('<f', body, 68)[0] == layout.TEXT_W
    assert layout.TEXT_X == 8 and max(layout.LINES) + layout.TEXT_SIZE / 2 < 222


def test_tab_is_the_terrain_part():
    tab = [body for tag, body in sections(layout.tab_layout()) if tag == b'pic1' and body[12:14] == b's0'][0]
    other = [body for tag, body in sections(base.main_layout()) if tag == b'pic1' and body[12:14] == b's0'][0]
    assert tab[36:76] == other[36:76]  # 同じ場所・同じ大きさ


def test_header_is_stable():
    assert layout.header() == layout.header() and len(layout.images()) == 2
